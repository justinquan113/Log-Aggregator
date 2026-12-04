
#include "common.h"
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <string.h>

queue_t g_queue;
int     g_worker_count = DEFAULT_WORKERS;
volatile sig_atomic_t g_shutdown = 0;
volatile sig_atomic_t g_reload   = 0;

/*
 * dispatcher_run takes an int, but pthread_create demands
 * void *(*)(void *). This adapts between them.
 */
static void *dispatcher_thread(void *arg){
    dispatcher_run(*(int *)arg, -1);  /* -1 = poll() ignores this slot; no socket in this test */
    return NULL;
}

/* write() the whole string in ONE call */
static void send(int fd, const char *s){
    if(write(fd, s, strlen(s)) < 0){
        perror("test: write");
    }
}

int main(void){
    queue_init(&g_queue);

    if(mkfifo(FIFO_PATH, 0666) < 0 && errno != EEXIST){
        perror("test: mkfifo");
        return 1;
    }

    int fd = open(FIFO_PATH, O_RDWR | O_NONBLOCK);
    if(fd < 0){
        perror("test: open fifo");
        return 1;
    }
    
    if(rules_init(RULES_PATH) < 0){
        fprintf(stderr, "test: rules_init failed on %s\n", RULES_PATH);
        return 1;
    }
    if(output_init() < 0){
        perror("test: output_init");
        return 1;
    }

    pthread_t worker;
    pthread_create(&worker, NULL, worker_main, &g_queue);

    pthread_t disp;
    pthread_create(&disp, NULL, dispatcher_thread, &fd);

    /*Test Cases*/
    send(fd, "WARN|auth|login failed for bob\n");   /* ordinary line   */
    send(fd, "garbage\n");                          /* no separators   */
    send(fd, "TRACE|auth|bad level\n");             /* unknown level   */
    send(fd, "WARN||empty source\n");               /* empty source    */
    send(fd, "\n");                                 /* blank - skipped */

    /* Two complete lines in ONE write*/
    send(fd, "INFO|web|first\nERROR|db|second\n");
    
    /*one complete message split into 3 writes*/
    send(fd, "INFO|ker");
    send(fd, "nel|split ");
    send(fd, "across three writes\n");

    /* A line longer than the 1026-byte accumulator*/
    {
        char big[2000];
        memset(big, 'x', sizeof big - 2);
        big[sizeof big - 2] = '\n';
        big[sizeof big - 1] = '\0';
        send(fd, big);
    }

    sleep(1);

    g_shutdown = 1;                 /* stops dispatcher_run  */
    pthread_join(disp, NULL);

    queue_shutdown(&g_queue);       /* stops the worker      */
    pthread_join(worker, NULL);

    queue_destroy(&g_queue);
    output_close_all();             /* flush the log files to disk */
    close(fd);
    unlink(FIFO_PATH);

    fprintf(stderr, "--- expected: 4 routed, 5 malformed (3 + 2 oversized fragments), 1 blank skipped ---\n");
    fprintf(stderr, "--- check with: cat logs/*.log ---\n");
    return 0;
}
