/**
 * @file agent_skills.c
 * @brief Skills system implementation
 */

#include "agent/agent_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>

void agent_skills_init(agent_t *agent) {
    if (!agent) return;
    memset(&agent->skills, 0, sizeof(agent->skills));
}

agent_err_t agent_skills_refresh(agent_t *agent) {
    if (!agent) return AGENT_ERR_INVALID_ARG;

    char skills_path[256];
    snprintf(skills_path, sizeof(skills_path), "%s/skills", agent->config.base_path);

    /* Store skills directory path */
    strncpy(agent->skills.skills_dir, skills_path, sizeof(agent->skills.skills_dir) - 1);
    agent->skills.skills_dir[sizeof(agent->skills.skills_dir) - 1] = '\0';

    /* Create skills directory if not exists */
    struct stat st;
    if (stat(skills_path, &st) != 0) {
        mkdir(skills_path, 0755);
    }

    /* Open skills directory */
    DIR *dir = opendir(skills_path);
    if (!dir) {
        return AGENT_OK; /* No skills yet, that's OK */
    }

    /* Reset count */
    agent->skills.count = 0;

    /* Scan for .md files */
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (agent->skills.count >= AGENT_MAX_SKILLS) break;

        /* Check for .md extension */
        size_t len = strlen(entry->d_name);
        if (len < 4) continue;
        if (strcmp(entry->d_name + len - 3, ".md") != 0) continue;

        /* Get full path */
        char full_path[AGENT_MAX_PATH_LEN];
        snprintf(full_path, sizeof(full_path), "%s/%s", skills_path, entry->d_name);

        /* Extract skill name (without .md) */
        size_t name_len = len - 3;  /* remove .md */
        if (name_len >= AGENT_MAX_NAME_LEN) name_len = AGENT_MAX_NAME_LEN - 1;

        agent_skill_entry_t *skill = &agent->skills.skills[agent->skills.count];

        /* Copy name to fixed-size array */
        strncpy(skill->name, entry->d_name, name_len);
        skill->name[name_len] = '\0';

        /* Copy path to fixed-size array */
        strncpy(skill->path, full_path, sizeof(skill->path) - 1);
        skill->path[sizeof(skill->path) - 1] = '\0';

        /* Try to read first line for description */
        FILE *f = fopen(full_path, "r");
        if (f) {
            char line[AGENT_MAX_DESC_LEN];
            if (fgets(line, sizeof(line), f)) {
                /* Skip # and whitespace */
                char *p = line;
                while (*p == '#' || *p == ' ') p++;
                /* Remove newline */
                char *nl = strchr(p, '\n');
                if (nl) *nl = '\0';
                strncpy(skill->description, p, AGENT_MAX_DESC_LEN - 1);
                skill->description[AGENT_MAX_DESC_LEN - 1] = '\0';
            }
            fclose(f);
        }

        skill->is_builtin = false;
        agent->skills.count++;
    }

    closedir(dir);

    /* Add built-in skills */
    /* TODO: Add skill-creator, file-writer, etc. */

    return AGENT_OK;
}

agent_err_t agent_skills_get_summary(agent_t *agent, char *buf, size_t buf_size) {
    if (!agent || !buf) return AGENT_ERR_INVALID_ARG;

    if (agent->skills.count == 0) {
        snprintf(buf, buf_size, "No skills available.");
        return AGENT_OK;
    }

    /* Build summary string */
    size_t offset = 0;
    int written = snprintf(buf + offset, buf_size - offset, "Available skills (use read_file tool to read full content):\n");
    if (written < 0) return AGENT_ERR_UNKNOWN;
    offset += written;

    for (size_t i = 0; i < agent->skills.count && offset < buf_size - 1; i++) {
        const agent_skill_entry_t *s = &agent->skills.skills[i];
        const char *desc = s->description[0] ? s->description : s->name;
        written = snprintf(buf + offset, buf_size - offset, "- %s: %s\n",
                          s->name, desc);
        if (written < 0) return AGENT_ERR_UNKNOWN;
        offset += written;
    }

    return AGENT_OK;
}
