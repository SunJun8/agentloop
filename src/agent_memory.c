/**
 * @file agent_memory.c
 * @brief Memory system implementation
 */

#include "agent/agent_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>

/* Memory file names */
static const char *memory_files[] = {
    "SOUL.md",      // AGENT_MEM_SOUL
    "MEMORY.md",    // AGENT_MEM_MEMORY
    "USER.md",      // AGENT_MEM_USER
};

/* Compile-time check */
_Static_assert(sizeof(memory_files) / sizeof(memory_files[0]) == AGENT_MEM_COUNT,
              "Memory files count mismatch");

/**
 * @brief Get full file path for memory type
 */
static void get_memory_path(const agent_t *agent, agent_memory_type_t type,
                            char *path, size_t path_size) {
    (void)type; // Index directly from type (0, 1, 2)
    snprintf(path, path_size, "%s/%s", agent->config.base_path, memory_files[type]);
}

/**
 * @brief Ensure directory exists (recursive using POSIX mkdir)
 */
static agent_err_t ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) {
        return S_ISDIR(st.st_mode) ? AGENT_OK : AGENT_ERR_IO;
    }

    /* Use POSIX mkdir for portability */
    if (mkdir(path, 0755) == 0) {
        return AGENT_OK;
    }
    return AGENT_ERR_IO;
}

agent_err_t agent_memory_load(agent_t *agent, agent_memory_type_t type) {
    if (!agent) return AGENT_ERR_INVALID_ARG;
    if (type < 0 || type >= AGENT_MEM_COUNT) return AGENT_ERR_INVALID_ARG;

    /* Free existing content */
    free(agent->memory[type].content);
    agent->memory[type].content = NULL;
    agent->memory[type].len = 0;

    /* Get file path */
    char path[256];
    get_memory_path(agent, type, path, sizeof(path));

    /* Open file */
    FILE *f = fopen(path, "r");
    if (!f) {
        /* File doesn't exist, that's OK */
        return AGENT_OK;
    }

    /* Read file content */
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (size > 0) {
        agent->memory[type].content = malloc(size + 1);
        if (!agent->memory[type].content) {
            fclose(f);
            return AGENT_ERR_NO_MEMORY;
        }

        size_t read_size = fread(agent->memory[type].content, 1, size, f);
        agent->memory[type].content[read_size] = '\0';
        agent->memory[type].len = read_size;
    }

    fclose(f);

    /* Store path */
    agent->memory[type].path = strdup(path);

    return AGENT_OK;
}

agent_err_t agent_memory_save(agent_t *agent, agent_memory_type_t type) {
    if (!agent) return AGENT_ERR_INVALID_ARG;
    if (type < 0 || type >= AGENT_MEM_COUNT) return AGENT_ERR_INVALID_ARG;

    /* Ensure directory exists */
    agent_err_t err = ensure_dir(agent->config.base_path);
    if (err != AGENT_OK) return err;

    /* Get file path */
    char path[256];
    get_memory_path(agent, type, path, sizeof(path));

    /* Open file for writing */
    FILE *f = fopen(path, "w");
    if (!f) {
        return AGENT_ERR_IO;
    }

    /* Write content */
    if (agent->memory[type].content && agent->memory[type].len > 0) {
        fwrite(agent->memory[type].content, 1, agent->memory[type].len, f);
    }

    fclose(f);

    /* Store path */
    free(agent->memory[type].path);
    agent->memory[type].path = strdup(path);

    return AGENT_OK;
}

agent_err_t agent_memory_append(agent_t *agent, agent_memory_type_t type,
                                const char *content, size_t len) {
    if (!agent || !content) return AGENT_ERR_INVALID_ARG;
    if (type < 0 || type >= AGENT_MEM_COUNT) return AGENT_ERR_INVALID_ARG;

    /* Calculate new size */
    size_t new_len = agent->memory[type].len + len;

    /* Reallocate buffer */
    char *new_content = realloc(agent->memory[type].content, new_len + 1);
    if (!new_content) {
        return AGENT_ERR_NO_MEMORY;
    }

    agent->memory[type].content = new_content;

    /* Append content */
    memcpy(agent->memory[type].content + agent->memory[type].len, content, len);
    agent->memory[type].content[new_len] = '\0';
    agent->memory[type].len = new_len;

    return AGENT_OK;
}
