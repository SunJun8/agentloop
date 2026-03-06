/**
 * @file agent_cmd.c
 * @brief Command-line interface for agent
 */

#include "agent/agent.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <getopt.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/types.h>

#ifndef __NUTTX__
#define DEFAULT_BASE_PATH "/tmp/.agent"
#else
#define DEFAULT_BASE_PATH "/data/.agent"
#endif

static void print_response(const agent_message_t *msg) {
    if (!msg) return;

    for (size_t i = 0; i < msg->block_count; i++) {
        if (msg->blocks[i].type == AGENT_CONTENT_TEXT) {
            printf("%s", msg->blocks[i].data.text.text);
        }
    }
    printf("\n");
}

static void print_usage(const char *prog) {
    printf("Usage: %s [OPTIONS]\n", prog);
    printf("\nOptions:\n");
    printf("  -s, --send <message>   Send message to agent\n");
    printf("  -i, --init             Initialize storage\n");
    printf("  -t, --status           Show status\n");
    printf("  -v, --verbose          Verbose output\n");
    printf("  -h, --help             Show this help\n");
}

int main(int argc, char *argv[]) {
    int opt;
    char *message = NULL;
    int do_init = 0;
    int do_status = 0;
    int verbose = 0;

    static struct option long_options[] = {
        {"send",    required_argument, 0, 's'},
        {"init",    no_argument,       0, 'i'},
        {"status",  no_argument,       0, 't'},
        {"verbose", no_argument,       0, 'v'},
        {"help",    no_argument,       0, 'h'},
        {0, 0, 0, 0}
    };

    while ((opt = getopt_long(argc, argv, "s:itvh", long_options, NULL)) != -1) {
        switch (opt) {
            case 's': message = optarg; break;
            case 'i': do_init = 1; break;
            case 't': do_status = 1; break;
            case 'v': verbose = 1; break;
            case 'h':
            default:
                print_usage(argv[0]);
                return (opt == 'h') ? 0 : 1;
        }
    }

    const char *base_path = getenv("AGENT_PATH");
    if (!base_path) base_path = DEFAULT_BASE_PATH;

    /* Initialize mode */
    if (do_init) {
        printf("Initializing agent at %s...\n", base_path);
        agent_err_t err = agent_init_storage(base_path);
        if (err != AGENT_OK) {
            fprintf(stderr, "Error: %s\n", agent_err_str(err));
            return 1;
        }
        printf("Done.\n");
        return 0;
    }

    /* Status mode */
    if (do_status) {
        printf("Agent Status:\n");
        printf("  Base path: %s\n", base_path);

        char path[256];
        snprintf(path, sizeof(path), "%s/SOUL.md", base_path);
        printf("  SOUL.md: %s\n", access(path, F_OK) == 0 ? "exists" : "missing");

        snprintf(path, sizeof(path), "%s/skills", base_path);
        DIR *dir = opendir(path);
        if (dir) {
            int count = 0;
            struct dirent *ent;
            while ((ent = readdir(dir))) {
                if (strstr(ent->d_name, ".md")) count++;
            }
            closedir(dir);
            printf("  Skills: %d\n", count);
        } else {
            printf("  Skills: 0\n");
        }

        return 0;
    }

    /* Send message mode */
    if (!message) {
        fprintf(stderr, "Error: no message. Use -s <message>\n");
        print_usage(argv[0]);
        return 1;
    }

    const char *api_key = getenv("ANTHROPIC_API_KEY");
    if (!api_key) {
        fprintf(stderr, "Error: ANTHROPIC_API_KEY not set\n");
        return 1;
    }

    agent_config_t config = {
        .api_key = api_key,
        .base_path = (char*)base_path,
        .verbose = verbose ? true : false,
    };

    agent_t *agent = agent_create(&config);
    if (!agent) {
        fprintf(stderr, "Error: failed to create agent\n");
        return 1;
    }

    agent_message_t *response = NULL;
    agent_err_t err = agent_send_message(agent, message, strlen(message), &response);

    if (err != AGENT_OK) {
        fprintf(stderr, "Error: %s\n", agent_err_str(err));
        agent_destroy(agent);
        return 1;
    }

    print_response(response);

    agent_message_free(response);
    agent_destroy(agent);

    return 0;
}
