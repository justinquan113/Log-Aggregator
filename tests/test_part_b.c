#include "common.h"

#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

queue_t g_queue;
int g_worker_count = DEFAULT_WORKERS;

size_t queue_depth(queue_t *q) {
    (void)q;
    return 0;
}

#define NUM_READERS     4
#define READER_ITERS 5000
#define WRITER_ITERS  200

static const char *TEST_RULES = "/tmp/test_b.conf";
static const char *BAD_RULES  = "/tmp/broken_test_b.conf";

static void write_temp_file(const char *path, const char *content) {
    FILE *fp = fopen(path, "w");
    assert(fp != NULL);
    fputs(content, fp);
    fclose(fp);
}

// Simulate worker thread, match rule then write log line
static void *reader_thread(void *arg) {
    int id = *(int *)arg;
    char line[MAX_LINE + 1];

    for (int i = 0; i < READER_ITERS; i++) {
        const char *src = (i % 2 == 0) ? "auth" : "net";
        level_t     lvl = (i % 2 == 0) ? LVL_WARN : LVL_ERROR;

        int idx = rules_match(src, lvl);
        assert(idx >= 0);

        snprintf(line, sizeof(line), "%s|%s|reader %d iter %d\n",
                 level_name(lvl), src, id, i);
        assert(output_write(idx, line) == 0);
    }
    return NULL;
}

// Simulate rules reload and config changes while workers are active
static void *writer_thread(void *arg) {
    (void)arg;

    for (int i = 0; i < WRITER_ITERS; i++) {
        int count = rules_reload(TEST_RULES);
        assert(count == 3);

        int rc;
        if (i % 2 == 0) {
            rc = rules_set("max_size", "4096");
        } else {
            rc = rules_set("max_size", "8192");
        }
        assert(rc == 0);
    }
    return NULL;
}

int main(void) {
    // Remove old test logs
    unlink("logs/test_auth.log");
    unlink("logs/test_all.log");

    write_temp_file(TEST_RULES,
        "# test rules for Part B\n"
        "auth WARN  logs/test_auth.log\n"
        "net  ERROR logs/test_all.log\n"
        "*    INFO  logs/test_all.log\n");

    write_temp_file(BAD_RULES,
        "auth NOTALEVEL logs/test_auth.log\n");

    // Stage 1
    assert(output_init() == 0);
    assert(rules_init(TEST_RULES) == 0);

    // First match wins, below min_level drops
    assert(rules_match("auth", LVL_WARN)  == 0); // hits rule 0: auth WARN
    assert(rules_match("auth", LVL_INFO)  == 2); // misses rule 0, hits rule 2: * INFO 
    assert(rules_match("auth", LVL_DEBUG) == -1); // misses all rules

    // Bad reload should fail and preserve table
    assert(rules_reload(BAD_RULES) == -1);
    assert(rules_match("auth", LVL_WARN) == 0);

    // Live config validation
    assert(rules_set("max_size", "0")     == -1);
    assert(rules_set("max_size", "-10")   == -1);
    assert(rules_set("level",    "BOGUS") == -1);
    assert(rules_set("level",    "WARN")  == 0);
    assert(rules_match("auth", LVL_INFO)  == -1); // blocked by daemon-wide floor
    assert(rules_set("level",    "DEBUG") == 0);  // reset before concurrent test

    // Stage 2: Concurrent stress test (4 readers + 1 writer)
    pthread_t readers[NUM_READERS];
    int       ids[NUM_READERS];
    pthread_t writer;

    for (int i = 0; i < NUM_READERS; i++) {
        ids[i] = i;
        assert(pthread_create(&readers[i], NULL, reader_thread, &ids[i]) == 0);
    }
    assert(pthread_create(&writer, NULL, writer_thread, NULL) == 0);

    for (int i = 0; i < NUM_READERS; i++) {
        pthread_join(readers[i], NULL);
    }
    pthread_join(writer, NULL);

    // Stage 3: Verify counts and clean up
    unsigned long expected = (unsigned long)NUM_READERS * READER_ITERS;
    unsigned long actual   = output_lines_written();
    printf("Lines written: %lu (expected %lu)\n", actual, expected);
    assert(actual == expected);


    // verify rotation created .1 backup files
    struct stat st;
    assert(stat("logs/test_auth.log.1", &st) == 0);
    assert(stat("logs/test_all.log.1", &st) == 0);

    // verify output_write handles lines missing a trailing '\n' (as dispatcher sends)
    assert(output_write(0, "WARN|auth|no trailing newline") == 0);

    // verify control_handle commands
    char reply[REPLY_MAX];

    assert(control_handle("status", reply, sizeof(reply)) == 0);
    assert(strstr(reply, "state: on") != NULL);
    assert(strstr(reply, "lines_written:") != NULL);
    assert(strstr(reply, "current_size:") != NULL);
    assert(strstr(reply, "OK\n") != NULL);

    assert(control_handle("off", reply, sizeof(reply)) == 0);
    assert(rules_match("auth", LVL_WARN) == -1);

    assert(control_handle("on", reply, sizeof(reply)) == 0);
    assert(rules_match("auth", LVL_WARN) == 0);

    assert(control_handle("set max_size 1024", reply, sizeof(reply)) == 0);
    assert(control_handle("set level WARN", reply, sizeof(reply)) == 0);
    assert(rules_match("auth", LVL_INFO) == -1);
    assert(control_handle("set level DEBUG", reply, sizeof(reply)) == 0);

    assert(control_handle("reload", reply, sizeof(reply)) == 0);
    assert(strstr(reply, "rules_loaded:") != NULL);
    assert(strstr(reply, "OK\n") != NULL);

    assert(control_handle("bogus", reply, sizeof(reply)) == -1);
    assert(strncmp(reply, "ERR ", 4) == 0);
    
    output_close_all();
    unlink(TEST_RULES);
    unlink(BAD_RULES);

    printf("test_part_b PASSED\n");
    return 0;
}
