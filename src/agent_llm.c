/**
 * @file agent_llm.c
 * @brief LLM client implementation
 */

#include "agent/agent_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

/* Check if curl is available - use -DHAVE_LIBCURL to enable */
#if AGENT_PLATFORM_LINUX && HAVE_LIBCURL
#include <curl/curl.h>
#define USE_CURL 1
#else
#define USE_CURL 0
#endif

/*============================================================================
 * HTTP Response Callback (Linux only)
 *===========================================================================*/

#if AGENT_PLATFORM_LINUX
static size_t write_callback(void *contents, size_t size, size_t nmemb,
                              void *userp) {
    size_t realsize = size * nmemb;
    agent_llm_buffer_t *buf = (agent_llm_buffer_t *)userp;

    if (buf->len + realsize > buf->capacity) {
        /* Grow buffer */
        size_t new_capacity = buf->capacity * 2;
        char *new_data = realloc(buf->data, new_capacity);
        if (!new_data) return 0;
        buf->data = new_data;
        buf->capacity = new_capacity;
    }

    memcpy(buf->data + buf->len, contents, realsize);
    buf->len += realsize;
    buf->data[buf->len] = '\0';

    return realsize;
}
#endif

/*============================================================================
 * JSON Building
 *===========================================================================*/

cJSON *agent_build_request_json(agent_t *agent) {
    if (!agent) return NULL;

    cJSON *root = cJSON_CreateObject();
    if (!root) return NULL;

    /* Add model */
    const char *model = agent->config.model ? agent->config.model : "claude-sonnet-4-6";
    cJSON_AddStringToObject(root, "model", model);

    /* Add max_tokens */
    uint32_t max_tokens = agent->config.max_tokens ? agent->config.max_tokens : 1024;
    cJSON_AddNumberToObject(root, "max_tokens", max_tokens);

    /* Build messages array */
    cJSON *messages = cJSON_CreateArray();
    if (!messages) {
        cJSON_Delete(root);
        return NULL;
    }
    cJSON_AddItemToObject(root, "messages", messages);

    /* Add conversation messages */
    pthread_mutex_lock(&agent->conversation.mutex);
    for (size_t i = 0; i < agent->conversation.count; i++) {
        cJSON *msg = cJSON_CreateObject();
        if (!msg) continue;

        const char *role_str = (agent->conversation.entries[i].role == AGENT_ROLE_USER) ? "user" : "assistant";
        cJSON_AddStringToObject(msg, "role", role_str);

        /* Build content */
        cJSON *content = cJSON_CreateObject();
        if (content && agent->conversation.entries[i].content) {
            cJSON_AddStringToObject(content, "type", "text");
            cJSON_AddStringToObject(content, "text", agent->conversation.entries[i].content);
            cJSON_AddItemToObject(msg, "content", content);
        }

        cJSON_AddItemToArray(messages, msg);
    }
    pthread_mutex_unlock(&agent->conversation.mutex);

    /* Add tools if available */
    if (agent->tools.count > 0) {
        cJSON *tools = cJSON_CreateArray();
        if (tools) {
            for (size_t i = 0; i < agent->tools.count; i++) {
                cJSON *tool = cJSON_CreateObject();
                if (!tool) continue;

                cJSON_AddStringToObject(tool, "name", agent->tools.tools[i].name);
                cJSON_AddStringToObject(tool, "description",
                    agent->tools.tools[i].description ? agent->tools.tools[i].description : "");

                /* Build input schema */
                cJSON *input_schema = cJSON_CreateObject();
                cJSON_AddStringToObject(input_schema, "type", "object");
                cJSON *properties = cJSON_CreateObject();

                for (size_t j = 0; j < agent->tools.tools[i].param_count; j++) {
                    cJSON *prop = cJSON_CreateObject();
                    cJSON_AddStringToObject(prop, "type",
                        agent->tools.tools[i].params[j].type ? agent->tools.tools[i].params[j].type : "string");
                    if (agent->tools.tools[i].params[j].description) {
                        cJSON_AddStringToObject(prop, "description",
                            agent->tools.tools[i].params[j].description);
                    }
                    cJSON_AddItemToObject(properties,
                        agent->tools.tools[i].params[j].name, prop);
                }

                cJSON_AddItemToObject(input_schema, "properties", properties);
                cJSON_AddItemToObject(tool, "input_schema", input_schema);

                cJSON_AddItemToArray(tools, tool);
            }
            cJSON_AddItemToObject(root, "tools", tools);
        }
    }

    return root;
}

/*============================================================================
 * JSON Parsing
 *===========================================================================*/

agent_err_t agent_parse_response_json(cJSON *root, agent_message_t *msg) {
    if (!root || !msg) return AGENT_ERR_INVALID_ARG;

    memset(msg, 0, sizeof(*msg));

    /* Check for error in response */
    cJSON *type = cJSON_GetObjectItem(root, "type");
    if (type && strcmp(type->valuestring, "error") == 0) {
        return AGENT_ERR_API;
    }

    /* Extract content */
    cJSON *content_array = cJSON_GetObjectItem(root, "content");
    if (!content_array || !cJSON_IsArray(content_array)) {
        return AGENT_ERR_PARSE;
    }

    msg->timestamp = time(NULL);
    msg->block_count = cJSON_GetArraySize(content_array);
    msg->block_capacity = msg->block_count;

    if (msg->block_count > 0) {
        msg->blocks = calloc(msg->block_count, sizeof(agent_content_block_t));
        if (!msg->blocks) {
            return AGENT_ERR_NO_MEMORY;
        }
    }

    /* Parse each content block */
    cJSON *block;
    size_t idx = 0;
    cJSON_ArrayForEach(block, content_array) {
        cJSON *block_type = cJSON_GetObjectItem(block, "type");
        if (!block_type || !block_type->valuestring) continue;

        if (strcmp(block_type->valuestring, "text") == 0) {
            msg->blocks[idx].type = AGENT_CONTENT_TEXT;
            cJSON *text = cJSON_GetObjectItem(block, "text");
            if (text && text->valuestring) {
                msg->blocks[idx].data.text.text = strdup(text->valuestring);
                msg->blocks[idx].data.text.len = strlen(text->valuestring);
            }
            idx++;
        } else if (strcmp(block_type->valuestring, "tool_use") == 0) {
            msg->blocks[idx].type = AGENT_CONTENT_TOOL_USE;
            cJSON *tool_id = cJSON_GetObjectItem(block, "id");
            cJSON *tool_name = cJSON_GetObjectItem(block, "name");
            cJSON *tool_input = cJSON_GetObjectItem(block, "input");

            if (tool_id && tool_id->valuestring) {
                msg->blocks[idx].data.tool_use.id = strdup(tool_id->valuestring);
            }
            if (tool_name && tool_name->valuestring) {
                msg->blocks[idx].data.tool_use.name = strdup(tool_name->valuestring);
            }
            if (tool_input) {
                char *input_str = cJSON_PrintUnformatted(tool_input);
                if (input_str) {
                    msg->blocks[idx].data.tool_use.input = input_str;
                    msg->blocks[idx].data.tool_use.input_len = strlen(input_str);
                }
            }
            idx++;
        }
    }

    msg->block_count = idx;
    return AGENT_OK;
}

/*============================================================================
 * LLM API Call
 *===========================================================================*/

agent_err_t agent_llm_call(agent_t *agent, agent_message_t **response) {
    if (!agent || !response) return AGENT_ERR_INVALID_ARG;
    *response = NULL;

    /* Check config */
    if (!agent->config.api_key) return AGENT_ERR_CONFIG;

#if USE_CURL
    /* Initialize LLM state if needed */
    if (!agent->llm.response.data) {
        agent->llm.response.capacity = AGENT_MAX_MESSAGE_SIZE * 4;
        agent->llm.response.data = malloc(agent->llm.response.capacity);
        if (!agent->llm.response.data) return AGENT_ERR_NO_MEMORY;
    }
    agent->llm.response.len = 0;

    /* Build request JSON */
    cJSON *request = agent_build_request_json(agent);
    if (!request) return AGENT_ERR_NO_MEMORY;

    char *request_str = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);

    if (!request_str) return AGENT_ERR_NO_MEMORY;

    /* Setup curl */
    CURL *curl = curl_easy_init();
    if (!curl) {
        free(request_str);
        return AGENT_ERR_NETWORK;
    }

    /* Set headers */
    struct curl_slist *headers = NULL;
    char auth_header[256];
    snprintf(auth_header, sizeof(auth_header), "x-api-key: %s",
             agent->config.api_key ? agent->config.api_key : "");
    headers = curl_slist_append(headers, auth_header);
    headers = curl_slist_append(headers, "anthropic-version: 2023-06-01");
    headers = curl_slist_append(headers, "content-type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL,
                     agent->config.api_url ? agent->config.api_url :
                     "https://api.anthropic.com/v1/messages");
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request_str);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &agent->llm.response);

    /* Perform request */
    CURLcode res = curl_easy_perform(curl);

    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    free(request_str);

    if (res != CURLE_OK) {
        agent_log(agent, AGENT_LOG_ERROR, "curl error: %s", curl_easy_strerror(res));
        return AGENT_ERR_NETWORK;
    }

    if (http_code != 200) {
        agent_log(agent, AGENT_LOG_ERROR, "HTTP error: %ld, response: %s",
                  http_code, agent->llm.response.data);
        return AGENT_ERR_API;
    }

    /* Parse response */
    cJSON *json = cJSON_Parse(agent->llm.response.data);
    if (!json) {
        agent_log(agent, AGENT_LOG_ERROR, "Failed to parse LLM response");
        return AGENT_ERR_PARSE;
    }

    *response = calloc(1, sizeof(agent_message_t));
    if (!*response) {
        cJSON_Delete(json);
        return AGENT_ERR_NO_MEMORY;
    }

    agent_err_t err = agent_parse_response_json(json, *response);
    cJSON_Delete(json);

    return err;

#else
    /* NuttX: Not implemented yet */
    (void)agent;
    (void)response;
    return AGENT_ERR_CONFIG;
#endif
}
