#include <unistd.h>
#include "common.h"
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <string.h>

int g_worker_count = DEFAULT_WORKERS;
volatile sig_atomic_t g_shutdown = 0;
volatile sig_atomic_t g_reload = 0;
queue_t g_queue;

int main(int argc, char *argv[]){
    int opt;
    /*get the number of workers set by the user*/
    while((opt = getopt(argc, argv, "w:")) != -1){
        if(opt == 'w'){
            g_worker_count = atoi(optarg);
            if(g_worker_count < 1 || g_worker_count > MAX_WORKERS){
                fprintf(stderr, "there must be 1 to %d workers\n", MAX_WORKERS);
                return 1;
            }
        }
        else{
            fprintf(stderr, "Incorrect signal flag, must be -w\n");
            return 1;
        }
    }
    /*create FIFO file*/
    if(mkfifo(FIFO_PATH, 0666) < 0 && errno != EEXIST){
        perror("logd: mkfifo");
        return 1;
    }

    int fd = open(FIFO_PATH, O_RDWR | O_NONBLOCK);
    if(fd < 0){
        perror("logd: open fifo");
        return 1;
    }

    queue_init(&g_queue);
    pthread_t id[MAX_WORKERS];
    int threads_started = 0;
    /*create threads for each worker*/
    for(int i = 0; i < g_worker_count; i++){
        int rc = pthread_create(&id[i], NULL, worker_main, &g_queue);
        if(rc != 0){
            fprintf(stderr, "logd: pthread_create: %s\n", strerror(rc));
            break;
        }
        threads_started++;
    }
    dispatcher_run(fd);
    
    /*wakes up every worker so they can exit*/
    queue_shutdown(&g_queue);

    /*exit thread for each thread*/
    for(int i = 0; i < threads_started; i++){
        pthread_join(id[i], NULL);
    }
    
    queue_destroy(&g_queue);
    close(fd);
    unlink(FIFO_PATH);
    return 0;
}