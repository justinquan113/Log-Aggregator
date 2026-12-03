
#include "common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N_MESSAGES 10000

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

    /*wait for the producer to finish pushing BEFORE shutting the queue
      down, or we would cut it off mid-run*/
    pthread_join(id1, NULL);

    /*wake the consumer so it can drain and exit, then wait for it*/
    queue_shutdown(&q);
    pthread_join(id2, NULL);

    queue_destroy(&q);

    printf("pushed  %d\n", pushed);
    printf("popped  %d\n", popped);
    printf("\n%s\n", (pushed == popped) ? "PASS" : "FAIL");

    return (pushed == popped) ? 0 : 1;
}
