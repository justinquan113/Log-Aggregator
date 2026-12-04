#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "common.h"

extern int rules_copy_path(int idx, char *buf, size_t buf_sz);
extern size_t rules_get_max_size(void);

#define MAX_OUTPUT_FILES 128

typedef struct {
    char path[MAX_PATH_LEN];
    int fd;
    unsigned long lines;
    off_t size;
    pthread_mutex_t lock;
} output_file_t;

static output_file_t g_files[MAX_OUTPUT_FILES];
static int g_file_count = 0;
static pthread_mutex_t g_table_lock = PTHREAD_MUTEX_INITIALIZER;

int output_init(void) {
    // mkdir() system call, LOG_DIR has the path
    // 0 indicates octal: owner rwx (7), group and others rx (5)
    if (mkdir(LOG_DIR, 0755) != 0 && errno != EEXIST) {
        return -1;
    }

    // reset file table and initialize per-file mutexes
    pthread_mutex_lock(&g_table_lock);
    g_file_count = 0;
    for (int i = 0; i < MAX_OUTPUT_FILES; i++) {
        g_files[i].path[0] = '\0';
        g_files[i].fd = -1;
        g_files[i].lines = 0;
        g_files[i].size = 0;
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
    g_files[slot].size = 0;

    pthread_mutex_unlock(&g_table_lock);
    return slot;
}

/* Caller MUST hold f->lock.
Closes x.log, removes x.log.1 if present, renames x.log -> x.log.1,
reopens a new x.log, and syncs f->size with lseek().
*/
static int rotate_file(output_file_t *f) {
    char backup[MAX_PATH_LEN + 4];
    snprintf(backup, sizeof(backup), "%s.1", f->path);

    close(f->fd);
    f->fd = -1;

    // remove existing .1 backup if present
    struct stat st;
    if (stat(backup, &st) == 0) {
        if (unlink(backup) != 0 && errno != ENOENT) {
            return -1;
        }
    }

    // move current log to .1 and open a fresh log file
    if (rename(f->path, backup) != 0) {
        return -1;
    }

    f->fd = open(f->path, O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (f->fd < 0) {
        return -1;
    }

    off_t end = lseek(f->fd, 0, SEEK_END);
    f->size = (end >= 0) ? end : 0;
    return 0;
}

int output_write(int idx, const char *line) {
    if (idx < 0 || !line) {
        return -1;
    }

    // grab path and max_size under rules read lock before touching any file lock
    char path[MAX_PATH_LEN];
    if (rules_copy_path(idx, path, sizeof(path)) != 0) {
        return -1;
    }
    size_t max_size = rules_get_max_size();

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
        off_t end = lseek(f->fd, 0, SEEK_END);
        f->size = (end >= 0) ? end : 0;
    }

    // ensure line ends with '\n' so every log entry is one complete line
    char out_buf[MAX_LINE + 2];
    size_t len = strlen(line);
    if (len > MAX_LINE) {
        len = MAX_LINE;
    }
    memcpy(out_buf, line, len);
    if (len == 0 || out_buf[len - 1] != '\n') {
        out_buf[len++] = '\n';
    }

    size_t written = 0;
    while (written < len) {
        ssize_t n = write(f->fd, out_buf + written, len - written);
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
        written += (size_t)n;
    }

    f->lines++;

    // rotate if file has reached or passed max_size
    struct stat st;
    if (fstat(f->fd, &st) == 0) {
        f->size = st.st_size;
        if (st.st_size >= 0 && (size_t)st.st_size >= max_size) {
            if (rotate_file(f) != 0) {
                pthread_mutex_unlock(&f->lock);
                return -1;
            }
        }
    }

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

// total current byte size across open log files for logctl status
size_t output_current_bytes(void) {
    pthread_mutex_lock(&g_table_lock);
    int n = g_file_count;
    pthread_mutex_unlock(&g_table_lock);

    size_t total = 0;
    for (int i = 0; i < n; i++) {
        pthread_mutex_lock(&g_files[i].lock);
        if (g_files[i].fd >= 0 && g_files[i].size > 0) {
            total += (size_t)g_files[i].size;
        }
        pthread_mutex_unlock(&g_files[i].lock);
    }
    return total;
}
