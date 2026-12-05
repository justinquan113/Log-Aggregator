#include <stdio.h>
#include <string.h>

#include "common.h"

extern size_t output_current_bytes(void);

int control_handle(const char *cmd, char *reply, size_t reply_sz) {
    if (!reply || reply_sz == 0) {
        return -1;
    }
    if (!cmd || cmd[0] == '\0') {
        snprintf(reply, reply_sz, "ERR empty command\n");
        return -1;
    }

    char verb[32];
    char arg1[32];
    char arg2[64];
    char extra[2];

    int n = sscanf(cmd, "%31s %31s %63s %1s", verb, arg1, arg2, extra);
    if (n < 1) {
        snprintf(reply, reply_sz, "ERR empty command\n");
        return -1;
    }

    if (strcmp(verb, "status") == 0 && n == 1) {
        // follow lock order: rules -> queue -> per-file, never overlapping
        rules_read_begin();
        int enabled = g_cfg.enabled;
        size_t max_size = g_cfg.max_size;
        level_t min_level = g_cfg.min_level;
        rules_read_end();

        size_t depth = queue_depth(&g_queue);
        unsigned long written = output_lines_written();
        size_t cur_bytes = output_current_bytes(); 

        snprintf(reply, reply_sz,
                 "state: %s\n"
                 "workers: %d\n"
                 "queue_depth: %zu\n"
                 "lines_written: %lu\n"
                 "current_size: %zu\n"
                 "max_size: %zu\n"
                 "level: %s\n"
                 "OK\n",
                 enabled ? "on" : "off",
                 g_worker_count,
                 depth,
                 written,
                 cur_bytes,
                 max_size,
                 level_name(min_level));
        return 0;
    }

    if (strcmp(verb, "on") == 0 && n == 1) {
        rules_write_begin();
        g_cfg.enabled = 1;
        rules_write_end();

        snprintf(reply, reply_sz, "OK\n");
        return 0;
    }

    if (strcmp(verb, "off") == 0 && n == 1) {
        rules_write_begin();
        g_cfg.enabled = 0;
        rules_write_end();

        snprintf(reply, reply_sz, "OK\n");
        return 0;
    }

    if (strcmp(verb, "set") == 0 && n == 3) {
        // rules_set() takes the writer lock internally
        if (rules_set(arg1, arg2) == 0) {
            snprintf(reply, reply_sz, "OK\n");
            return 0;
        }
        snprintf(reply, reply_sz, "ERR invalid key or value\n");
        return -1;
    }

    if (strcmp(verb, "reload") == 0 && n == 1) {
        // rules_reload() takes the writer lock internally
        int count = rules_reload(RULES_PATH);
        if (count >= 0) {
            snprintf(reply, reply_sz, "rules_loaded: %d\nOK\n", count);
            return 0;
        }
        snprintf(reply, reply_sz, "ERR failed to reload rules\n");
        return -1;
    }

    snprintf(reply, reply_sz, "ERR unknown command\n");
    return -1;
}
