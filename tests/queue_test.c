
#include "common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>   /* usleep */

#define N_MESSAGES 5000

static queue_t q;

static int pushed = 0;
static int popped = 0;

static void *producer(void *arg){
    (void)arg;

    for(int i = 0; i < N_MESSAGES; i++){
        char line[MAX_LINE + 1];
        snprintf(line, sizeof line, "msg %d", i);

        /*returns 0 only if the queue is shutting down*/
        if(!queue_push(&q, line)){
            break;
        }
        pushed++;
    }

    return NULL;
}

static void *consumer(void *arg){
    (void)arg;
    msg_t m;

    /*queue_pop returns 0 only when the queue is shutting down AND empty,
      so this drains everything before exiting*/
    while(queue_pop(&q, &m)){
        popped++;

        /*Deliberately slower than the producer, so a backlog builds up*/
        usleep(20);
    }

    return NULL;
}

int main(void){
    printf("QUEUE TEST - %d messages, queue capacity %d\n",
           N_MESSAGES, QUEUE_CAP);

    queue_init(&q);

    pthread_t id1, id2;
    pthread_create(&id1, NULL, producer, NULL);
    pthread_create(&id2, NULL, consumer, NULL);

   
    pthread_join(id1, NULL);

    size_t queued_at_shutdown = queue_depth(&q);

    /*wake the consumer so it can drain and exit, then wait for it*/
    queue_shutdown(&q);
    pthread_join(id2, NULL);

    size_t depth_after = queue_depth(&q);
    queue_destroy(&q);

    printf("pushed              %d\n", pushed);
    printf("popped              %d\n", popped);
    printf("queued at shutdown  %zu\n", queued_at_shutdown);
    printf("depth after drain   %zu\n", depth_after);

    int no_loss  = (pushed == popped);
    int drained  = (depth_after == 0);
    int exercised = (queued_at_shutdown > 0);

    if(!exercised){
        printf("\nWARNING: queue was empty at shutdown - drain path not exercised\n");
    }

    printf("\n%s\n", (no_loss && drained) ? "PASS" : "FAIL");

    return (no_loss && drained) ? 0 : 1;
}
