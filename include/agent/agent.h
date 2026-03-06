/**
 * @file agent.h
 * @brief AI Agent Framework Public API for Embedded Systems
 *
 * A lightweight AI agent framework supporting ReAct loop,
 * tool execution, skills system, and persistent memory.
 */

#ifndef AGENT_AGENT_H
#define AGENT_AGENT_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Version and Configuration
 *===========================================================================*/

#define AGENT_VERSION_MAJOR 1
#define AGENT_VERSION_MINOR 0
#define AGENT_VERSION_PATCH 0

/* Platform detection */
#if defined(__NUTTX__)
    #define AGENT_PLATFORM_NUTTX 1
    #define AGENT_PLATFORM_LINUX 0
#else
    #define AGENT_PLATFORM_NUTTX 0
    #define AGENT_PLATFORM_LINUX 1
#endif

/* Configurable limits (can be overridden via compile flags) */
#ifndef AGENT_MAX_TOOLS
#define AGENT_MAX_TOOLS          16
#endif

#ifndef AGENT_MAX_SKILLS
#define AGENT_MAX_SKILLS         16
#endif

#ifndef AGENT_MAX_TOOL_ITER
#define AGENT_MAX_TOOL_ITER      5
#endif

#ifndef AGENT_MAX_MESSAGE_SIZE
#define AGENT_MAX_MESSAGE_SIZE   4096
#endif

#ifndef AGENT_MAX_CONVERSATION_TURNS
#define AGENT_MAX_CONVERSATION_TURNS  32
#endif

#ifndef AGENT_MAX_TIMERS
#define AGENT_MAX_TIMERS         8
#endif

#ifndef AGENT_MAX_TOOL_PARAMS
#define AGENT_MAX_TOOL_PARAMS    8
#endif

#ifndef AGENT_MAX_NAME_LEN
#define AGENT_MAX_NAME_LEN       32
#endif

#ifndef AGENT_MAX_PATH_LEN
#define AGENT_MAX_PATH_LEN       128
#endif

#ifndef AGENT_MAX_DESC_LEN
#define AGENT_MAX_DESC_LEN       256
#endif

/*============================================================================
 * Error Codes
 *===========================================================================*/

typedef enum {
    AGENT_OK = 0,
    AGENT_ERR_UNKNOWN = -1,
    AGENT_ERR_INVALID_ARG = -2,
    AGENT_ERR_NO_MEMORY = -3,
    AGENT_ERR_NETWORK = -4,
    AGENT_ERR_API = -5,
    AGENT_ERR_PARSE = -6,
    AGENT_ERR_IO = -7,
    AGENT_ERR_CONFIG = -8,
    AGENT_ERR_PERMISSION = -9,
    AGENT_ERR_TIMEOUT = -10,
    AGENT_ERR_MAX_ITER = -11,
    AGENT_ERR_NOT_FOUND = -12,
    AGENT_ERR_FULL = -13,
} agent_err_t;

/* Get human-readable error string */
const char *agent_err_str(agent_err_t err);

/*============================================================================
 * Configuration
 *===========================================================================*/

typedef struct {
    const char *api_key;        /* API key for LLM service */
    const char *api_url;        /* API endpoint URL */
    const char *model;          /* Model identifier */
    const char *base_path;      /* Storage base path */
    uint32_t max_tokens;        /* Max tokens per response */
    bool verbose;               /* Enable verbose logging */
} agent_config_t;

/*============================================================================
 * Message Types
 *===========================================================================*/

typedef enum {
    AGENT_ROLE_USER = 0,
    AGENT_ROLE_ASSISTANT = 1,
} agent_role_t;

typedef enum {
    AGENT_CONTENT_TEXT = 0,
    AGENT_CONTENT_TOOL_USE = 1,
    AGENT_CONTENT_TOOL_RESULT = 2,
} agent_content_type_t;

typedef struct {
    agent_content_type_t type;
    union {
        struct {
            char *text;
            size_t len;
        } text;
        struct {
            char *id;
            char *name;
            char *input;      /* JSON string */
            size_t input_len;
        } tool_use;
        struct {
            char *tool_use_id;
            char *content;
            bool is_error;
        } tool_result;
    } data;
} agent_content_block_t;

typedef struct {
    uint64_t timestamp;
    uint32_t turn_id;
    agent_content_block_t *blocks;
    size_t block_count;
    size_t block_capacity;
} agent_message_t;

/*============================================================================
 * Tool System
 *===========================================================================*/

struct agent_s;
typedef struct agent_s agent_t;

typedef agent_err_t (*agent_tool_fn)(agent_t *agent, const char *input,
                                      char **output, size_t *output_len);

typedef struct {
    const char *name;
    const char *type;         /* "string", "number", "boolean" */
    const char *description;
    bool required;
} agent_tool_param_t;

typedef struct {
    const char *name;
    const char *description;
    agent_tool_fn execute;
    agent_tool_param_t params[AGENT_MAX_TOOL_PARAMS];
    size_t param_count;
} agent_tool_t;

/* Register a tool */
agent_err_t agent_register_tool(agent_t *agent, const agent_tool_t *tool);

/* Get tools schema as JSON (caller frees with free()) */
agent_err_t agent_get_tools_schema(agent_t *agent, char **schema, size_t *len);

/*============================================================================
 * Timer System
 *===========================================================================*/

typedef enum {
    AGENT_TIMER_DISABLED = 0,
    AGENT_TIMER_ENABLED  = 1,
    AGENT_TIMER_ONESHOT  = 2,
} agent_timer_flags_t;

typedef void (*agent_timer_cb)(agent_t *agent, void *user_data);

typedef struct {
    const char *name;
    uint32_t interval_ms;
    agent_timer_flags_t flags;
    agent_timer_cb callback;
    void *user_data;
    bool trigger_llm;
    const char *llm_prompt;
    uint8_t priority;
} agent_timer_t;

/* Register a timer, returns timer_id (>=0 success) */
int agent_register_timer(agent_t *agent, const agent_timer_t *timer);

/* Unregister a timer */
agent_err_t agent_unregister_timer(agent_t *agent, int timer_id);

/* Enable/disable timer */
agent_err_t agent_timer_enable(agent_t *agent, int timer_id, bool enable);

/*============================================================================
 * Skills System
 *===========================================================================*/

/* Refresh skills index by scanning directory */
agent_err_t agent_skills_refresh(agent_t *agent);

/* Get skills summary for system prompt */
agent_err_t agent_skills_get_summary(agent_t *agent, char *buf, size_t buf_size);

/*============================================================================
 * Memory System
 *===========================================================================*/

typedef enum {
    AGENT_MEM_SOUL = 0,    /* Agent identity/personality */
    AGENT_MEM_MEMORY = 1,  /* Persistent memories */
    AGENT_MEM_USER = 2,    /* User preferences */
    AGENT_MEM_COUNT = 3,
} agent_memory_type_t;

/* Load memory from storage */
agent_err_t agent_memory_load(agent_t *agent, agent_memory_type_t type);

/* Save memory to storage */
agent_err_t agent_memory_save(agent_t *agent, agent_memory_type_t type);

/* Append content to memory */
agent_err_t agent_memory_append(agent_t *agent, agent_memory_type_t type,
                                 const char *content, size_t len);

/*============================================================================
 * Agent Core
 *===========================================================================*/

/* Create agent with config */
agent_t *agent_create(const agent_config_t *config);

/* Destroy agent */
void agent_destroy(agent_t *agent);

/* Send message and get response (single request mode) */
agent_err_t agent_send_message(agent_t *agent,
                                const char *message, size_t len,
                                agent_message_t **response);

/* Free a message */
void agent_message_free(agent_message_t *msg);

/* Initialize storage (create directories, default files) */
agent_err_t agent_init_storage(const char *base_path);

/* Get current tick in milliseconds (platform abstraction) */
uint32_t agent_get_tick_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* AGENT_AGENT_H */
