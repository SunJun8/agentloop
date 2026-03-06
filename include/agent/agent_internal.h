/**
 * @file agent_internal.h
 * @brief Internal API definitions for AI Agent Framework
 *
 * This file contains internal structures, functions, and definitions
 * used by the agent implementation. Not exposed to external users.
 */

#ifndef AGENT_AGENT_INTERNAL_H
#define AGENT_AGENT_INTERNAL_H

#include "agent/agent.h"
#include "cJSON.h"
#include <pthread.h>
#include <stdarg.h>
#include <time.h>
#include <stdint.h>

/*============================================================================
 * Logging System
 *===========================================================================*/

/** Log levels */
typedef enum {
    AGENT_LOG_DEBUG = 0,
    AGENT_LOG_INFO,
    AGENT_LOG_WARN,
    AGENT_LOG_ERROR
} agent_log_level_t;

/**
 * @brief Log callback function type
 * @param agent Agent instance
 * @param level Log level
 * @param fmt Format string
 * @param args Format arguments (va_list)
 */
typedef void (*agent_log_cb)(agent_t *agent, agent_log_level_t level,
                             const char *fmt, va_list args);

/**
 * @brief Log a message
 * @param agent Agent instance
 * @param level Log level
 * @param fmt Printf-style format string
 * @param ... Format arguments
 */
void agent_log(agent_t *agent, agent_log_level_t level, const char *fmt, ...);

/**
 * @brief Convert log level to string
 * @param level Log level
 * @return String representation
 */
const char *agent_log_level_str(agent_log_level_t level);

/*============================================================================
 * Message Queue
 *===========================================================================*/

/** Thread-safe message queue */
typedef struct {
    agent_message_t *messages[AGENT_MAX_CONVERSATION_TURNS];
    size_t head;
    size_t tail;
    size_t count;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
} agent_queue_t;

/**
 * @brief Initialize message queue
 * @param agent Agent instance
 * @return Error code
 */
agent_err_t agent_queue_init(agent_t *agent);

/**
 * @brief Cleanup message queue
 * @param agent Agent instance
 */
void agent_queue_cleanup(agent_t *agent);

/**
 * @brief Push message to queue
 * @param agent Agent instance
 * @param msg Message to push
 * @return Error code
 */
agent_err_t agent_queue_push(agent_t *agent, const agent_message_t *msg);

/**
 * @brief Pop message from queue
 * @param agent Agent instance
 * @param msg Output message
 * @param timeout_ms Timeout in milliseconds (0 = infinite)
 * @return Error code
 */
agent_err_t agent_queue_pop(agent_t *agent, agent_message_t **msg,
                              uint32_t timeout_ms);

/*============================================================================
 * Conversation Management
 *===========================================================================*/

/** Single conversation entry */
typedef struct {
    agent_role_t role;
    char *content;
    size_t len;
} agent_conv_entry_t;

/** Conversation store */
typedef struct {
    agent_conv_entry_t entries[AGENT_MAX_CONVERSATION_TURNS];
    size_t count;
    pthread_mutex_t mutex;
} agent_conversation_t;

/**
 * @brief Initialize conversation
 * @param agent Agent instance
 * @return Error code
 */
agent_err_t agent_conv_init(agent_t *agent);

/**
 * @brief Append message to conversation
 * @param agent Agent instance
 * @param role Message role
 * @param content Message content
 * @param len Content length
 * @return Error code
 */
agent_err_t agent_conv_append(agent_t *agent, agent_role_t role,
                               const char *content, size_t len);

/**
 * @brief Clear conversation
 * @param agent Agent instance
 */
void agent_conv_clear(agent_t *agent);

/*============================================================================
 * Skills System
 *===========================================================================*/

/** Single skill entry */
typedef struct {
    char name[AGENT_MAX_NAME_LEN];
    char path[AGENT_MAX_PATH_LEN];
    char description[AGENT_MAX_DESC_LEN];
    bool is_builtin;
} agent_skill_entry_t;

/** Skills store */
typedef struct {
    agent_skill_entry_t skills[AGENT_MAX_SKILLS];
    size_t count;
    char skills_dir[AGENT_MAX_PATH_LEN];
    pthread_mutex_t mutex;
} agent_skills_store_t;

/**
 * @brief Initialize skills store
 * @param agent Agent instance
 */
void agent_skills_init(agent_t *agent);

/**
 * @brief Refresh skills from disk
 * @param agent Agent instance
 * @return Error code
 */
agent_err_t agent_skills_refresh(agent_t *agent);

/**
 * @brief Get skills summary for LLM context
 * @param agent Agent instance
 * @param buf Output buffer
 * @param buf_size Buffer size
 * @return Error code
 */
agent_err_t agent_skills_get_summary(agent_t *agent, char *buf, size_t buf_size);

/*============================================================================
 * Timer System
 *===========================================================================*/

/** Timer entry (internal) */
typedef struct {
    agent_timer_t config;
    uint32_t last_trigger_ms;
    int id;
} agent_timer_entry_t;

/** Timers store */
typedef struct {
    agent_timer_entry_t timers[AGENT_MAX_TIMERS];
    size_t count;
    int next_id;
    pthread_mutex_t mutex;
} agent_timers_t;

/*============================================================================
 * Tools System
 *===========================================================================*/

/** Tools store */
typedef struct {
    agent_tool_t tools[AGENT_MAX_TOOLS];
    size_t count;
} agent_tools_store_t;

/**
 * @brief Initialize tools store
 * @param agent Agent instance
 * @return Error code
 */
agent_err_t agent_tools_init(agent_t *agent);

/**
 * @brief Execute a tool by name
 * @param agent Agent instance
 * @param name Tool name
 * @param id Tool use ID
 * @param input Tool input JSON
 * @param result Output result (must be freed)
 * @param result_len Output result length
 * @return Error code
 */
agent_err_t agent_execute_tool(agent_t *agent, const char *name,
                               const char *id, const char *input,
                               char **result, size_t *result_len);

/*============================================================================
 * LLM Client
 *===========================================================================*/

/** LLM response buffer */
typedef struct {
    char *data;
    size_t len;
    size_t capacity;
} agent_llm_buffer_t;

/** LLM client state */
typedef struct {
    agent_llm_buffer_t response;
} agent_llm_state_t;

/**
 * @brief Build request JSON from agent state
 * @param agent Agent instance
 * @return JSON object (must be freed with cJSON_Delete)
 */
cJSON *agent_build_request_json(agent_t *agent);

/**
 * @brief Parse response JSON into message structure
 * @param root Response JSON object
 * @param msg Output message structure
 * @return Error code
 */
agent_err_t agent_parse_response_json(cJSON *root, agent_message_t *msg);

/**
 * @brief Call LLM API
 * @param agent Agent instance
 * @param response Output response message (must be freed)
 * @return Error code
 */
agent_err_t agent_llm_call(agent_t *agent, agent_message_t **response);

/*============================================================================
 * Memory System
 *===========================================================================*/

/** Memory entry */
typedef struct {
    char *content;
    size_t len;
    char *path;
} agent_memory_entry_t;

/**
 * @brief Load memory from file
 * @param agent Agent instance
 * @param type Memory type
 * @return Error code
 */
agent_err_t agent_memory_load(agent_t *agent, agent_memory_type_t type);

/**
 * @brief Save memory to file
 * @param agent Agent instance
 * @param type Memory type
 * @return Error code
 */
agent_err_t agent_memory_save(agent_t *agent, agent_memory_type_t type);

/**
 * @brief Append content to memory
 * @param agent Agent instance
 * @param type Memory type
 * @param content Content to append
 * @param len Content length
 * @return Error code
 */
agent_err_t agent_memory_append(agent_t *agent, agent_memory_type_t type,
                                const char *content, size_t len);

/*============================================================================
 * Main Agent Structure
 *===========================================================================*/

/** Forward declaration */
struct agent_s {
    /* Configuration */
    agent_config_t config;

    /* State */
    bool initialized;
    bool verbose;

    /* Memory */
    agent_memory_entry_t memory[AGENT_MEM_COUNT];

    /* Conversation */
    agent_conversation_t conversation;

    /* Tools */
    agent_tools_store_t tools;

    /* Skills */
    agent_skills_store_t skills;

    /* Timers */
    agent_timers_t timers;

    /* Queue */
    agent_queue_t queue;

    /* LLM client */
    agent_llm_state_t llm;

    /* Logging */
    agent_log_cb log_callback;
};

/*============================================================================
 * Utilities
 *===========================================================================*/

/**
 * @brief Get current tick count in milliseconds
 * @return Tick count
 */
uint32_t agent_get_tick_ms(void);

#endif /* AGENT_AGENT_INTERNAL_H */
