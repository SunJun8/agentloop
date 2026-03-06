/**
 * @file agent_tools.c
 * @brief Tool system implementation
 */

#include "agent/agent_internal.h"
#include <stdlib.h>
#include <string.h>

agent_err_t agent_tools_init(agent_t *agent) {
    if (!agent) return AGENT_ERR_INVALID_ARG;

    memset(&agent->tools, 0, sizeof(agent_tools_store_t));

    return AGENT_OK;
}

agent_err_t agent_register_tool(agent_t *agent, const agent_tool_t *tool) {
    if (!agent || !tool) return AGENT_ERR_INVALID_ARG;

    if (!tool->name || !tool->execute) return AGENT_ERR_INVALID_ARG;

    if (agent->tools.count >= AGENT_MAX_TOOLS) {
        return AGENT_ERR_FULL;
    }

    /* Check for duplicate */
    for (size_t i = 0; i < agent->tools.count; i++) {
        if (strcmp(agent->tools.tools[i].name, tool->name) == 0) {
            return AGENT_ERR_INVALID_ARG;
        }
    }

    /* Copy tool definition */
    agent->tools.tools[agent->tools.count] = *tool;
    agent->tools.count++;

    return AGENT_OK;
}

agent_err_t agent_get_tools_schema(agent_t *agent, char **schema, size_t *len) {
    if (!agent || !schema || !len) return AGENT_ERR_INVALID_ARG;

    if (agent->tools.count == 0) {
        *schema = strdup("[]");
        *len = 2;
        return AGENT_OK;
    }

    cJSON *tools_array = cJSON_CreateArray();
    if (!tools_array) return AGENT_ERR_NO_MEMORY;

    for (size_t i = 0; i < agent->tools.count; i++) {
        const agent_tool_t *tool = &agent->tools.tools[i];

        cJSON *tool_obj = cJSON_CreateObject();
        cJSON_AddStringToObject(tool_obj, "name", tool->name);

        /* Build input_schema */
        cJSON *input_schema = cJSON_CreateObject();
        cJSON_AddStringToObject(input_schema, "type", "object");

        cJSON *properties = cJSON_CreateObject();
        cJSON *required = cJSON_CreateArray();

        for (size_t j = 0; j < tool->param_count; j++) {
            const agent_tool_param_t *param = &tool->params[j];

            cJSON *prop = cJSON_CreateObject();
            cJSON_AddStringToObject(prop, "type", param->type);
            cJSON_AddStringToObject(prop, "description", param->description);
            cJSON_AddItemToObject(properties, param->name, prop);

            if (param->required) {
                cJSON_AddItemToArray(required, cJSON_CreateString(param->name));
            }
        }

        cJSON_AddItemToObject(input_schema, "properties", properties);
        cJSON_AddItemToObject(input_schema, "required", required);

        cJSON_AddItemToObject(tool_obj, "input_schema", input_schema);
        cJSON_AddItemToArray(tools_array, tool_obj);
    }

    *schema = cJSON_PrintUnformatted(tools_array);
    cJSON_Delete(tools_array);

    if (!*schema) return AGENT_ERR_NO_MEMORY;

    *len = strlen(*schema);
    return AGENT_OK;
}

