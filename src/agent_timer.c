/**
 * @file agent_timer.c
 * @brief Schedulable timer system
 */

#include "agent/agent_internal.h"
#include <stdlib.h>
#include <string.h>

int agent_register_timer(agent_t *agent, const agent_timer_t *timer) {
    if (!agent || !timer) return -1;

    pthread_mutex_lock(&agent->timers.mutex);

    if (agent->timers.count >= AGENT_MAX_TIMERS) {
        pthread_mutex_unlock(&agent->timers.mutex);
        return -1;
    }

    agent_timer_entry_t *entry = &agent->timers.timers[agent->timers.count];
    entry->config = *timer;
    entry->last_trigger_ms = agent_get_tick_ms();
    entry->id = agent->timers.next_id++;

    agent->timers.count++;

    pthread_mutex_unlock(&agent->timers.mutex);

    return entry->id;
}

agent_err_t agent_unregister_timer(agent_t *agent, int timer_id) {
    if (!agent) return AGENT_ERR_INVALID_ARG;

    pthread_mutex_lock(&agent->timers.mutex);

    for (size_t i = 0; i < agent->timers.count; i++) {
        if (agent->timers.timers[i].id == timer_id) {
            /* Remove by shifting remaining entries */
            memmove(&agent->timers.timers[i],
                    &agent->timers.timers[i + 1],
                    (agent->timers.count - i - 1) * sizeof(agent_timer_entry_t));
            agent->timers.count--;
            pthread_mutex_unlock(&agent->timers.mutex);
            return AGENT_OK;
        }
    }

    pthread_mutex_unlock(&agent->timers.mutex);
    return AGENT_ERR_NOT_FOUND;
}

agent_err_t agent_timer_enable(agent_t *agent, int timer_id, bool enable) {
    if (!agent) return AGENT_ERR_INVALID_ARG;

    pthread_mutex_lock(&agent->timers.mutex);

    for (size_t i = 0; i < agent->timers.count; i++) {
        if (agent->timers.timers[i].id == timer_id) {
            if (enable) {
                agent->timers.timers[i].config.flags |= AGENT_TIMER_ENABLED;
            } else {
                agent->timers.timers[i].config.flags &= ~AGENT_TIMER_ENABLED;
            }
            pthread_mutex_unlock(&agent->timers.mutex);
            return AGENT_OK;
        }
    }

    pthread_mutex_unlock(&agent->timers.mutex);
    return AGENT_ERR_NOT_FOUND;
}

void agent_timer_tick(agent_t *agent) {
    if (!agent) return;

    uint32_t now = agent_get_tick_ms();

    pthread_mutex_lock(&agent->timers.mutex);

    for (size_t i = 0; i < agent->timers.count; i++) {
        agent_timer_entry_t *entry = &agent->timers.timers[i];

        if (!(entry->config.flags & AGENT_TIMER_ENABLED)) continue;

        if (now - entry->last_trigger_ms >= entry->config.interval_ms) {
            entry->last_trigger_ms = now;

            /* Execute callback */
            if (entry->config.callback) {
                entry->config.callback(agent, entry->config.user_data);
            }

            /* Trigger LLM if requested */
            if (entry->config.trigger_llm && entry->config.llm_prompt) {
                /* Create message and push to queue */
                agent_message_t msg = {0};
                agent_queue_push(agent, &msg);
            }

            /* Disable oneshot timers */
            if (entry->config.flags & AGENT_TIMER_ONESHOT) {
                entry->config.flags &= ~AGENT_TIMER_ENABLED;
            }
        }
    }

    pthread_mutex_unlock(&agent->timers.mutex);
}

