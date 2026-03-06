/**
 * @file agent_core.c
 * @brief Core agent implementation with ReAct loop
 */

#include "agent/agent_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <time.h>

/*============================================================================
 * Error Strings
 *===========================================================================*/

static const char *error_strings[] = {
    "OK",                    /* 0 */
    "UNKNOWN",               /* -1 */
    "INVALID_ARG",           /* -2 */
    "NO_MEMORY",             /* -3 */
    "NETWORK",               /* -4 */
    "API",                   /* -5 */
    "PARSE",                 /* -6 */
    "IO",                    /* -7 */
    "CONFIG",                /* -8 */
    "PERMISSION",            /* -9 */
    "TIMEOUT",               /* -10 */
    "MAX_ITER",              /* -11 */
    "NOT_FOUND",             /* -12 */
    "FULL",                  /* -13 */
};

const char *agent_err_str(agent_err_t err) {
    int idx = -err;
    if (idx >= 0 && idx < (int)(sizeof(error_strings) / sizeof(error_strings[0]))) {
        return error_strings[idx] ? error_strings[idx] : "UNKNOWN";
    }
    return "UNKNOWN";
}

/*============================================================================
 * Logging
 *===========================================================================*/

void agent_log(agent_t *agent, agent_log_level_t level, const char *fmt, ...) {
    if (!agent || !fmt) return;

    if (agent->verbose || level >= AGENT_LOG_WARN) {
        fprintf(stderr, "[%s] ", agent_log_level_str(level));

        va_list args;
        va_start(args, fmt);
        vfprintf(stderr, fmt, args);
        va_end(args);

        fprintf(stderr, "\n");
    }

    if (agent->log_callback) {
        va_list args;
        va_start(args, fmt);
        agent->log_callback(agent, level, fmt, args);
        va_end(args);
    }
}

const char *agent_log_level_str(agent_log_level_t level) {
    switch (level) {
        case AGENT_LOG_DEBUG: return "DEBUG";
        case AGENT_LOG_INFO:  return "INFO";
        case AGENT_LOG_WARN: return "WARN";
        case AGENT_LOG_ERROR: return "ERROR";
        default: return "UNKNOWN";
    }
}

/*============================================================================
 * Message Free
 *===========================================================================*/

void agent_message_free(agent_message_t *msg) {
    if (!msg) return;

    for (size_t i = 0; i < msg->block_count; i++) {
        agent_content_block_t *block = &msg->blocks[i];

        switch (block->type) {
            case AGENT_CONTENT_TEXT:
                free(block->data.text.text);
                break;
            case AGENT_CONTENT_TOOL_USE:
                free(block->data.tool_use.id);
                free(block->data.tool_use.name);
                free(block->data.tool_use.input);
                break;
            case AGENT_CONTENT_TOOL_RESULT:
                free(block->data.tool_result.tool_use_id);
                free(block->data.tool_result.content);
                break;
        }
    }

    free(msg->blocks);
    free(msg);
}

/*============================================================================
 * Tool Execution
 *===========================================================================*/

agent_err_t agent_execute_tool(agent_t *agent, const char *name,
                               const char *id, const char *input,
                               char **result, size_t *result_len) {
    if (!agent || !name || !result || !result_len) return AGENT_ERR_INVALID_ARG;

    *result = NULL;
    *result_len = 0;

    /* Find tool */
    agent_tool_t *tool = NULL;
    for (size_t i = 0; i < agent->tools.count; i++) {
        if (strcmp(agent->tools.tools[i].name, name) == 0) {
            tool = &agent->tools.tools[i];
            break;
        }
    }

    if (!tool) {
        agent_log(agent, AGENT_LOG_ERROR, "Tool not found: %s", name);
        return AGENT_ERR_NOT_FOUND;
    }

    if (!tool->execute) {
        agent_log(agent, AGENT_LOG_ERROR, "Tool has no execute function: %s", name);
        return AGENT_ERR_CONFIG;
    }

    agent_log(agent, AGENT_LOG_INFO, "Executing tool: %s", name);

    /* Execute tool */
    return tool->execute(agent, input, result, result_len);
}

/*============================================================================
 * Timer Tick
 *===========================================================================*/

/* Note: agent_timer_tick is implemented in agent_timer.c */
void agent_timer_tick(agent_t *agent);

/*============================================================================
 * Main ReAct Loop
 *===========================================================================*/

static agent_err_t agent_main_loop_impl(agent_t *agent,
                                       agent_message_t **final_response) {
    agent_err_t err;

    for (int iter = 0; iter < AGENT_MAX_TOOL_ITER; iter++) {
        /* Check timers */
        agent_timer_tick(agent);

        /* Call LLM */
        agent_message_t *response = NULL;
        err = agent_llm_call(agent, &response);

        if (err != AGENT_OK) {
            agent_log(agent, AGENT_LOG_ERROR, "LLM call failed: %s",
                     agent_err_str(err));
            return err;
        }

        /* Check for tool_use blocks */
        bool has_tool_use = false;
        for (size_t i = 0; i < response->block_count; i++) {
            if (response->blocks[i].type == AGENT_CONTENT_TOOL_USE) {
                has_tool_use = true;
                break;
            }
        }

        if (!has_tool_use) {
            /* No tool use, this is final response */
            *final_response = response;
            return AGENT_OK;
        }

        /* Execute tools and collect results */
        for (size_t i = 0; i < response->block_count; i++) {
            agent_content_block_t *block = &response->blocks[i];

            if (block->type == AGENT_CONTENT_TOOL_USE) {
                char *result = NULL;
                size_t result_len = 0;

                err = agent_execute_tool(agent,
                                         block->data.tool_use.name,
                                         block->data.tool_use.id,
                                         block->data.tool_use.input,
                                         &result, &result_len);

                /* Build user message with tool_result */
                char result_msg[AGENT_MAX_MESSAGE_SIZE];
                snprintf(result_msg, sizeof(result_msg),
                         "Tool %s returned: %s",
                         block->data.tool_use.name,
                         result ? result : "error");

                agent_conv_append(agent, AGENT_ROLE_USER,
                                result_msg, strlen(result_msg));

                free(result);
            } else if (block->type == AGENT_CONTENT_TEXT) {
                /* Append text to conversation */
                agent_conv_append(agent, AGENT_ROLE_ASSISTANT,
                                 block->data.text.text,
                                 block->data.text.len);
            }
        }

        /* Free this response and continue loop */
        agent_message_free(response);
    }

    return AGENT_ERR_MAX_ITER;
}

/*============================================================================
 * Public API
 *===========================================================================*/

agent_t *agent_create(const agent_config_t *config) {
    if (!config || !config->api_key) {
        return NULL;
    }

    agent_t *agent = calloc(1, sizeof(agent_t));
    if (!agent) return NULL;

    /* Copy config */
    agent->config = *config;

    /* Set defaults */
    if (!agent->config.api_url) {
        agent->config.api_url = "https://api.anthropic.com/v1/messages";
    }
    if (!agent->config.model) {
        agent->config.model = "claude-sonnet-4-6";
    }
    if (!agent->config.base_path) {
#if AGENT_PLATFORM_NUTTX
        agent->config.base_path = "/data/.agent";
#else
        agent->config.base_path = getenv("AGENT_PATH");
        if (!agent->config.base_path) {
            agent->config.base_path = "/tmp/.agent";
        }
#endif
    }
    if (!agent->config.max_tokens) {
        agent->config.max_tokens = 1024;
    }

    agent->verbose = agent->config.verbose;

    /* Initialize subsystems */
    pthread_mutex_init(&agent->timers.mutex, NULL);

    agent_queue_init(agent);
    agent_conv_init(agent);
    agent_tools_init(agent);
    agent_skills_init(agent);

    /* Initialize LLM response buffer */
    agent->llm.response.capacity = AGENT_MAX_MESSAGE_SIZE * 4;
    agent->llm.response.data = malloc(agent->llm.response.capacity);
    agent->llm.response.len = 0;

// #if AGENT_PLATFORM_LINUX && HAVE_LIBCURL
//     /* Initialize libcurl */
//     static bool curl_initialized = false;
//     if (!curl_initialized) {
//         curl_global_init(CURL_GLOBAL_DEFAULT);
//         curl_initialized = true;
//     }
// #endif

    agent->initialized = true;

    return agent;
}

void agent_destroy(agent_t *agent) {
    if (!agent) return;

    /* Cleanup memory */
    for (int i = 0; i < AGENT_MEM_COUNT; i++) {
        free(agent->memory[i].content);
        agent->memory[i].content = NULL;
        free(agent->memory[i].path);
        agent->memory[i].path = NULL;
    }

    /* Cleanup conversation */
    agent_conv_clear(agent);
    pthread_mutex_destroy(&agent->conversation.mutex);

    /* Cleanup queue */
    agent_queue_cleanup(agent);

    /* Cleanup LLM response buffer */
    free(agent->llm.response.data);
    agent->llm.response.data = NULL;

    /* Cleanup timers mutex */
    pthread_mutex_destroy(&agent->timers.mutex);

    /* Cleanup skills mutex */
    pthread_mutex_destroy(&agent->skills.mutex);

    free(agent);
}

agent_err_t agent_send_message(agent_t *agent,
                              const char *message, size_t len,
                              agent_message_t **response) {
    if (!agent || !message || !response) return AGENT_ERR_INVALID_ARG;
    if (!agent->initialized) return AGENT_ERR_CONFIG;

    /* Clear conversation for single-request mode */
    agent_conv_clear(agent);

    /* Add user message */
    agent_err_t err = agent_conv_append(agent, AGENT_ROLE_USER, message, len);
    if (err != AGENT_OK) return err;

    /* Run main loop */
    return agent_main_loop_impl(agent, response);
}

agent_err_t agent_init_storage(const char *base_path) {
    if (!base_path) return AGENT_ERR_INVALID_ARG;

    char cmd[256];
    snprintf(cmd, sizeof(cmd), "mkdir -p %s/skills", base_path);
    system(cmd);

    /* Create default SOUL.md */
    char path[256];
    snprintf(path, sizeof(path), "%s/SOUL.md", base_path);
    FILE *f = fopen(path, "r");
    if (!f) {
        f = fopen(path, "w");
        if (f) {
            fputs("# SOUL\n\nYou are a helpful AI assistant.\n", f);
            fclose(f);
        }
    } else {
        fclose(f);
    }

    /* Create default MEMORY.md */
    snprintf(path, sizeof(path), "%s/MEMORY.md", base_path);
    f = fopen(path, "r");
    if (!f) {
        f = fopen(path, "w");
        if (f) {
            fputs("# Memory\n\nNo persistent memories yet.\n", f);
            fclose(f);
        }
    } else {
        fclose(f);
    }

    return AGENT_OK;
}

uint32_t agent_get_tick_ms(void) {
#if AGENT_PLATFORM_LINUX
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
#elif AGENT_PLATFORM_NUTTX
    return TICK2MSEC(clock_systime_ticks());
#else
    return 0;
#endif
}
