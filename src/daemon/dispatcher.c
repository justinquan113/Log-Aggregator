#include "common.h"
#include <unistd.h>
#include <poll.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>   

void dispatcher_run(int fifo_fd){
   
    /*accumulates messages from fifofd, x2 the MAX_LINE to hold mulitple messages*/
    char acc[2 * (MAX_LINE + 1)];

    /* how many bytes of acc are currently filled */
    size_t used = 0;         

    struct pollfd pfd;
    pfd.fd = fifo_fd;
    pfd.events = POLLIN;

    while(!g_shutdown){
        pfd.revents = 0;

        /* 200 ms timeout so the signal flags get checked a few times a
         * second even when the FIFO is completely idle. */
        int r = poll(&pfd, 1, 200);

        if(r < 0){
            if(errno == EINTR){
                continue;          /* a signal landed - not an error */
            }
            perror("dispatcher: poll");
            break;                 /* real failure - stop, don't hot-loop */
        }

        /* Signal handlers only set flags. The real work happens here, on a
         * normal thread, where locking is legal. */
        if(g_reload){
            fprintf(stderr, "dispatcher: SIGHUP (rules_reload is Week 2)\n");
            g_reload = 0;
        }
        if(g_shutdown){
            break;
        }

        if(r == 0){
            continue;             
        }

        /*Read the log messages and put in queue*/
        if(pfd.revents & POLLIN){
            
            if(used == sizeof(acc)){
                acc[sizeof(acc) - 1] = '\0';
                fprintf(stderr, "dispatcher: oversized line truncated\n");
                queue_push(&g_queue, acc);
                used = 0;
            }

            ssize_t n = read(pfd.fd, acc + used, sizeof(acc) - used);

            if(n < 0 && errno == EINTR){
                n = read(pfd.fd, acc + used, sizeof(acc) - used);
            }
            if(n > 0){
                used += n;
            }

            char *nl;
            /*nl returns a pointer to the first newline or NULL*/
            while((nl = memchr(acc, '\n', used)) != NULL){
                *nl = '\0';
                /*prevent newline at the start of acc which causes empty string*/
                if(nl != acc){
                    queue_push(&g_queue, acc);
                }

                size_t consumed = nl - acc + 1;
                /*shifts the remainder of messages in acc to the front of acc*/
                memmove(acc, acc + consumed, used-consumed);
                used -= consumed;
            }
        }
    }
}
