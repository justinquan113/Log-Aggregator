#include "common.h"
#include <stdio.h>

void *worker_main(void *arg){
    /*threads private stack*/
    queue_t *q = arg;
    msg_t msg;
    char src[MAX_SOURCE];
    level_t lvl;

    /*pop until queue is empty*/
    while(queue_pop(q, &msg)){
        if(msg_parse(msg.line, src, sizeof(src), &lvl) != 0){
           printf("Error Invalid Message\n");
           continue;
        }
        /*later is supposed to write to a file*/
        printf("worker: level= %s source= %s raw=%s\n", level_name(lvl), src, msg.line);
    }

    return NULL;
}
