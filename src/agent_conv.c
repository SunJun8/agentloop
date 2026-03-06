/**
 * @file agent_conv.c
 * @brief Conversation management implementation
 */

#include "agent/agent_internal.h"
#include <stdlib.h>
#include <string.h>

agent_err_t agent_conv_init(agent_t *agent) {
    if (!agent) return AGENT_ERR_INVALID_ARG;

    memset(&agent->conversation, 0, sizeof(agent_conversation_t));
    pthread_mutex_init(&agent->conversation.mutex, NULL);

    return AGENT_OK;
}

agent_err_t agent_conv_append(agent_t *agent, agent_role_t role,
                               const char *content, size_t len) {
    if (!agent) return AGENT_ERR_INVALID_ARG;

    pthread_mutex_lock(&agent->conversation.mutex);

    if (agent->conversation.count >= AGENT_MAX_CONVERSATION_TURNS) {
        pthread_mutex_unlock(&agent->conversation.mutex);
        return AGENT_ERR_FULL;
    }

    agent_conv_entry_t *entry = &agent->conversation.entries[agent->conversation.count];

    entry->role = role;

    if (content && len > 0) {
        entry->content = malloc(len + 1);
        if (!entry->content) {
            pthread_mutex_unlock(&agent->conversation.mutex);
            return AGENT_ERR_NO_MEMORY;
        }
        memcpy(entry->content, content, len);
        entry->content[len] = '\0';
        entry->len = len;
    } else {
        entry->content = NULL;
        entry->len = 0;
    }

    agent->conversation.count++;

    pthread_mutex_unlock(&agent->conversation.mutex);

    return AGENT_OK;
}

void agent_conv_clear(agent_t *agent) {
    if (!agent) return;

    pthread_mutex_lock(&agent->conversation.mutex);

    for (size_t i = 0; i < agent->conversation.count; i++) {
        free(agent->conversation.entries[i].content);
        agent->conversation.entries[i].content = NULL;
        agent->conversation.entries[i].len = 0;
    }

    agent->conversation.count = 0;

    pthread_mutex_unlock(&agent->conversation.mutex);
}
