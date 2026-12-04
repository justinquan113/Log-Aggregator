#include "common.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>



daemon_cfg_t g_cfg = { 
    .enabled = 1,
    .max_size = DEFAULT_MAX_SIZE,
    .min_level = LVL_DEBUG
};

static rule_t global_rules[MAX_RULES];
static int g_rule_count = 0;

// First readers-writers lock
static sem_t *g_rw_mutex = SEM_FAILED; // This was changed to pointer when switched to sem_open
static pthread_mutex_t g_rcount_mutex = PTHREAD_MUTEX_INITIALIZER;
static int g_read_count   = 0;

/* Retry sem_wait if something interrupts, sem_wait will return -1 and errno will be set to EINTR
When semaphore is > 0, sem_wait will return 0 and break out of loop */
static int sem_wait_retry(sem_t *sem) {
    while (sem_wait(sem) == -1) {
        if (errno != EINTR) {
            return -1;
        }
    }
    return 0;
}

//
void rules_read_begin(void) {
    pthread_mutex_lock(&g_rcount_mutex);
    g_read_count++;
    if (g_read_count == 1) {
        sem_wait_retry(g_rw_mutex);
    }
    pthread_mutex_unlock(&g_rcount_mutex);
}

void rules_read_end(void) {
    pthread_mutex_lock(&g_rcount_mutex);
    g_read_count--;
    if (g_read_count == 0) {
        sem_post(g_rw_mutex);
    }
    pthread_mutex_unlock(&g_rcount_mutex);
}

void rules_write_begin(void) {
    sem_wait_retry(g_rw_mutex);
}

void rules_write_end(void) {
    sem_post(g_rw_mutex);
}

int rules_init(const char *path) {
    char sem_name[32];
    snprintf(sem_name, sizeof(sem_name), "/logd_rw_%ld", (long)getpid());

    sem_unlink(sem_name); // clear leftover name from an earlier crash
    g_rw_mutex = sem_open(sem_name, O_CREAT | O_EXCL, 0600, 1);
    if (g_rw_mutex == SEM_FAILED) {
        return -1;
    }
    sem_unlink(sem_name); // auto-cleanup when the process exits

    g_read_count    = 0;
    g_rule_count    = 0;
    g_cfg.enabled   = 1;
    g_cfg.max_size  = DEFAULT_MAX_SIZE;
    g_cfg.min_level = LVL_DEBUG;

    if (rules_reload(path) < 0) {
        sem_close(g_rw_mutex);
        g_rw_mutex = SEM_FAILED;
        return -1;
    }
    return 0;
}

int rules_reload(const char *path) {
    if (!path) {
        return -1;
    }

    // Read only
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return -1;
    }

    rule_t temp[MAX_RULES];
    int count = 0;
    char line[512];

    while (fgets(line, sizeof(line), fp) != NULL) {
        // Skip whitespace
        char *p = line;
        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }

        // Skip empty lines
        if (*p == '\0' || *p == '#') {
            continue;
        }

        if (count >= MAX_RULES) {
            fclose(fp);
            return -1;
        }

        char src[MAX_SOURCE];
        char lvl_str[16];
        char out_path[MAX_PATH_LEN];
        char extra[2];

        // ensure 3 fields received
        if (sscanf(p, "%63s %15s %255s %1s", src, lvl_str, out_path, extra) != 3) {
            fclose(fp);
            return -1;
        }

        level_t lvl = level_parse(lvl_str);
        if (lvl == LVL_INVALID) {
            fclose(fp);
            return -1;
        }

        snprintf(temp[count].source, sizeof(temp[count].source), "%s", src);
        temp[count].min_level = lvl;
        snprintf(temp[count].path, sizeof(temp[count].path), "%s", out_path);
        count++;
    }

    if (ferror(fp)) {
        fclose(fp);
        return -1;
    }
    fclose(fp);

    rules_write_begin();
    if (count > 0) {
        memcpy(global_rules, temp, (size_t)count * sizeof(rule_t));
    }
    g_rule_count = count;
    rules_write_end();
    
    return count;

}

int rules_match(const char *source, level_t lvl) {
    if (!source || lvl == LVL_INVALID) {
        return -1;
    }

    int matched = -1;

    rules_read_begin();
    if (g_cfg.enabled && lvl >= g_cfg.min_level) {
        for (int i = 0; i < g_rule_count; i++) {
            int src_ok = (strcmp(global_rules[i].source, "*") == 0) ||
                        (strcmp(global_rules[i].source, source) == 0);
            if (src_ok && lvl >= global_rules[i].min_level) {
                matched = i;
                break;
            }
        }
    }
    rules_read_end();

    return matched;
}

int rules_set(const char *key, const char *value) {
    if (!key || !value) {
        return -1;
    }

    if (strcmp(key, "max_size") == 0) {
        if (value[0] == '\0' || value[0] == '-') {
            return -1;
        }
        errno = 0;
        char *end = NULL;
        unsigned long long sz = strtoull(value, &end, 10);
        if (errno != 0 || end == value || *end != '\0' || sz == 0) {
            return -1;
        }

        rules_write_begin();
        g_cfg.max_size = (size_t)sz;
        rules_write_end();
        return 0;
    }

    if (strcmp(key, "level") == 0) {
        level_t lvl = level_parse(value);
        if (lvl == LVL_INVALID) {
            return -1;
        }

        rules_write_begin();
        g_cfg.min_level = lvl;
        rules_write_end();
        return 0;
    }

    return -1;
}

// helper function for output.c, will copy file path for rule index
int rules_copy_path(int idx, char *buf, size_t buf_sz) {
    if (!buf || buf_sz == 0) {
        return -1;
    }

    int x = -1;
    rules_read_begin();
    if (idx >= 0 && idx < g_rule_count) {
        snprintf(buf, buf_sz, "%s", global_rules[idx].path);
        x = 0;
    }
    rules_read_end();

    return x;
}

// another helper function for output.c
size_t rules_get_max_size(void) {
    rules_read_begin();
    size_t sz = g_cfg.max_size;
    rules_read_end();
    return sz;
}
