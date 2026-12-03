#include <unistd.h>
#include "common.h"
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>

int g_worker_count = DEFAULT_WORKERS;
volatile sig_atomic_t g_shutdown = 0;
volatile sig_atomic_t g_reload = 0;
queue_t g_queue;

static void request_shutdown(int sig){
    (void)sig;
    g_shutdown = 1;
}

static void request_reload(int sig){
    (void)sig;
    g_reload = 1;
}

/*Tells the kernel what to do when a signal arrives*/
static void install_handlers(void){
    struct sigaction sa;

    /*clears sa*/
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    /*When SIGTERM arrives, run request_shutdown instead of killing the process*/
    sa.sa_handler = request_shutdown;
    sigaction(SIGTERM, &sa, NULL);   /* kill, kill -TERM */

    /*sets g_shutdown then workers clean drain the queue and shutdown*/
    /*prevents lost queue messages when hitting Ctrl-C*/
    sigaction(SIGINT,  &sa, NULL);   /* Ctrl-C           */

    /*When SIGHUP arrives, run request_reload instead of killing the process*/
    sa.sa_handler = request_reload;
    sigaction(SIGHUP,  &sa, NULL);   /* kill -HUP: reload rules.conf */


    signal(SIGPIPE, SIG_IGN);
}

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
    
    install_handlers();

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

    unlink(SOCK_PATH);

    /*creates a socket but with no address*/
    int lfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if(lfd < 0){
        perror("logd: socket");
        return 1;
    }

    /* socket() gave us an endpoint with no address. This struct is the
       address we are about to claim. */
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof addr.sun_path, "%s", SOCK_PATH);

    /*Gives the socket an address, creates /tmp/logd.sock on disk*/
    if(bind(lfd, (struct sockaddr *)&addr, sizeof addr) < 0){
        perror("logd: bind");
        return 1;
    }

    /* Start accepting connections*/
    if(listen(lfd, 8) < 0){
        perror("logd: listen");
        return 1;
    }

    /*check these: a failed rules_init leaves zero rules loaded, so every
      message is silently dropped and logs/ stays empty*/
    if(rules_init(RULES_PATH) < 0){
        fprintf(stderr, "logd: rules_init failed on %s\n", RULES_PATH);
        return 1;
    }
    if(output_init() < 0){
        perror("logd: output_init");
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
    dispatcher_run(fd, lfd);
    
    /*wakes up every worker so they can exit*/
    queue_shutdown(&g_queue);

    /*exit thread for each thread*/
    for(int i = 0; i < threads_started; i++){
        pthread_join(id[i], NULL);
    }
    
    queue_destroy(&g_queue);
    output_close_all();
    close(fd);
    close(lfd);
    unlink(FIFO_PATH);
    unlink(SOCK_PATH);
    return 0;
}
