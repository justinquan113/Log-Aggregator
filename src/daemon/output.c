#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "common.h"



extern int rules_copy_path(int idx, char *buf, size_t buf_sz);

#define MAX_OUTPUT_FILES 128

typedef struct {
    char path[MAX_PATH_LEN];
    int fd;
    unsigned long lines;
    pthread_mutex_t lock;
} output_file_t;

static output_file_t g_files[MAX_OUTPUT_FILES];
static int g_file_count = 0;
static pthread_mutex_t g_table_lock = PTHREAD_MUTEX_INITIALIZER;

int output_init(void) {
    /* mkdir() system call, LOG_DIR has the path,
    0 indicates number is octal, 7 gives owner read (4) write (2) and execute (1) permissions, group and others have read(4) and execute(1) */
    if (mkdir(LOG_DIR, 0755) != 0 && errno != EEXIST) {
        return -1;
    }

    // initiate mutex lock and increment global file count
    pthread_mutex_lock(&g_table_lock);
    g_file_count = 0;
    for (int i = 0; i < MAX_OUTPUT_FILES; i++) {
        g_files[i].path[0] = '\0';
        g_files[i].fd = -1;
        g_files[i].lines = 0;
        pthread_mutex_init(&g_files[i].lock, NULL);
    }
    pthread_mutex_unlock(&g_table_lock);
    return 0;
}

static int find_or_add_slot(const char *path) {
    pthread_mutex_lock(&g_table_lock);

    for (int i = 0; i < g_file_count; i++) {
        if (strcmp(g_files[i].path, path) == 0) {
            pthread_mutex_unlock(&g_table_lock);
            return i;
        } 
    }

    if (g_file_count >= MAX_OUTPUT_FILES) {
        pthread_mutex_unlock(&g_table_lock);
        return -1;
    }

    int slot = g_file_count++;
    snprintf(g_files[slot].path, sizeof(g_files[slot].path), "%s", path);
    g_files[slot].fd = -1;
    g_files[slot].lines = 0;

    pthread_mutex_unlock(&g_table_lock);
    return slot;
}

int output_write(int idx, const char *line) {
    if (idx < 0 || !line) {
        return -1;
    }

    char path[MAX_PATH_LEN];
    if (rules_copy_path(idx, path, sizeof(path)) != 0) {
        return -1;
    }

    int slot = find_or_add_slot(path);
    if (slot < 0) {
        return -1;
    }

    output_file_t *f = &g_files[slot];
    pthread_mutex_lock(&f->lock);

    if (f->fd < 0) {
        f->fd = open(f->path, O_WRONLY | O_APPEND | O_CREAT, 0644);
        if (f->fd < 0) {
            pthread_mutex_unlock(&f->lock);
            return -1;
        }
    }

    size_t len = strlen(line);
    size_t written = 0;
    while (written < len) {
        ssize_t n = write(f->fd, line + written, len - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            pthread_mutex_unlock(&f->lock);
            return -1;
        }
        if (n == 0) {
            pthread_mutex_unlock(&f->lock);
            return -1;
        }
        written += (ssize_t)n;
    }

    f->lines++;

    pthread_mutex_unlock(&f->lock);
    return 0;
}

void output_close_all(void) {
    pthread_mutex_lock(&g_table_lock);
    for (int i = 0; i < g_file_count; i++) {
        pthread_mutex_lock(&g_files[i].lock);
        if (g_files[i].fd >= 0) {
            close(g_files[i].fd);
            g_files[i].fd = -1;
        }
        pthread_mutex_unlock(&g_files[i].lock);
    }
    pthread_mutex_unlock(&g_table_lock);
}

unsigned long output_lines_written(void) {
    pthread_mutex_lock(&g_table_lock);
    int n = g_file_count;
    pthread_mutex_unlock(&g_table_lock);

    unsigned long total = 0;
    for (int i = 0; i < n; i++) {
        pthread_mutex_lock(&g_files[i].lock);
        total += g_files[i].lines;
        pthread_mutex_unlock(&g_files[i].lock);
    }
    return total;
}
