/**
 * @file agent_queue.c
 * @brief Thread-safe message queue implementation
 */

#include "agent/agent_internal.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>

agent_err_t agent_queue_init(agent_t *agent) {
    if (!agent) return AGENT_ERR_INVALID_ARG;

    memset(&agent->queue, 0, sizeof(agent_queue_t));

    pthread_mutex_init(&agent->queue.mutex, NULL);
    pthread_cond_init(&agent->queue.cond, NULL);

    return AGENT_OK;
}

void agent_queue_cleanup(agent_t *agent) {
    if (!agent) return;

    pthread_mutex_lock(&agent->queue.mutex);

    /* Free any remaining messages */
    for (size_t i = 0; i < agent->queue.count; i++) {
        size_t idx = (agent->queue.head + i) % AGENT_MAX_CONVERSATION_TURNS;
        if (agent->queue.messages[idx]) {
            agent_message_free(agent->queue.messages[idx]);
            agent->queue.messages[idx] = NULL;
        }
    }

    pthread_mutex_unlock(&agent->queue.mutex);

    pthread_cond_destroy(&agent->queue.cond);
    pthread_mutex_destroy(&agent->queue.mutex);
}

agent_err_t agent_queue_push(agent_t *agent, const agent_message_t *msg) {
    if (!agent || !msg) return AGENT_ERR_INVALID_ARG;

    pthread_mutex_lock(&agent->queue.mutex);

    if (agent->queue.count >= AGENT_MAX_CONVERSATION_TURNS) {
        pthread_mutex_unlock(&agent->queue.mutex);
        return AGENT_ERR_FULL;
    }

    /* Allocate and copy message */
    agent_message_t *new_msg = calloc(1, sizeof(agent_message_t));
    if (!new_msg) {
        pthread_mutex_unlock(&agent->queue.mutex);
        return AGENT_ERR_NO_MEMORY;
    }

    new_msg->timestamp = msg->timestamp;
    new_msg->turn_id = msg->turn_id;
    new_msg->block_count = msg->block_count;

    if (msg->block_count > 0) {
        new_msg->blocks = calloc(msg->block_count, sizeof(agent_content_block_t));
        if (!new_msg->blocks) {
            free(new_msg);
            pthread_mutex_unlock(&agent->queue.mutex);
            return AGENT_ERR_NO_MEMORY;
        }
        new_msg->block_capacity = msg->block_count;

        for (size_t i = 0; i < msg->block_count; i++) {
            new_msg->blocks[i].type = msg->blocks[i].type;
            /* Deep copy content based on type */
            switch (msg->blocks[i].type) {
                case AGENT_CONTENT_TEXT:
                    if (msg->blocks[i].data.text.text) {
                        new_msg->blocks[i].data.text.text =
                            strdup(msg->blocks[i].data.text.text);
                        new_msg->blocks[i].data.text.len =
                            msg->blocks[i].data.text.len;
                    }
                    break;
                default:
                    break;
            }
        }
    }

    agent->queue.messages[agent->queue.tail] = new_msg;
    agent->queue.tail = (agent->queue.tail + 1) % AGENT_MAX_CONVERSATION_TURNS;
    agent->queue.count++;

    pthread_cond_signal(&agent->queue.cond);
    pthread_mutex_unlock(&agent->queue.mutex);

    return AGENT_OK;
}

agent_err_t agent_queue_pop(agent_t *agent, agent_message_t **msg,
                              uint32_t timeout_ms) {
    if (!agent || !msg) return AGENT_ERR_INVALID_ARG;

    pthread_mutex_lock(&agent->queue.mutex);

    struct timespec ts;
    if (timeout_ms > 0) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += timeout_ms / 1000;
        ts.tv_nsec += (timeout_ms % 1000) * 1000000;
        if (ts.tv_nsec >= 1000000000) {
            ts.tv_sec++;
            ts.tv_nsec -= 1000000000;
        }
    }

    while (agent->queue.count == 0) {
        if (timeout_ms > 0) {
            int rc = pthread_cond_timedwait(&agent->queue.cond,
                                             &agent->queue.mutex, &ts);
            if (rc == ETIMEDOUT) {
                pthread_mutex_unlock(&agent->queue.mutex);
                return AGENT_ERR_TIMEOUT;
            }
        } else {
            pthread_cond_wait(&agent->queue.cond, &agent->queue.mutex);
        }
    }

    *msg = agent->queue.messages[agent->queue.head];
    agent->queue.messages[agent->queue.head] = NULL;
    agent->queue.head = (agent->queue.head + 1) % AGENT_MAX_CONVERSATION_TURNS;
    agent->queue.count--;

    pthread_mutex_unlock(&agent->queue.mutex);

    return AGENT_OK;
}
