#include "common.h"
#include <unistd.h>
#include <poll.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>


/* serve ONE logctl client, start to finish, then hang up.*/
static void serve_client(int listen_fd){
    /*accepts the socket*/
    int client_fd = accept(listen_fd, NULL, NULL);
    if(client_fd < 0){
        if(errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK){
            perror("dispatcher: accept");
        }
        return;
    }

    /*reads the command from logctl*/
    char cmd[MAX_LINE + 1];
    ssize_t n = read(client_fd, cmd, sizeof(cmd) - 1);
    if(n <= 0){
        close(client_fd);      
        return;
    }
    cmd[n] = '\0';

    /*strip the trailing newline logctl sends, control_handle expects the command alone*/
    char *nl = strchr(cmd, '\n');
    if(nl){
        *nl = '\0';
    }

    /*the response from the command from logctl*/
    char reply[REPLY_MAX];
    control_handle(cmd, reply, sizeof reply);

    /*writes the reply back to the socket which logctl will read*/
    size_t len = strlen(reply);
    if(len > 0 && write(client_fd, reply, len) < 0 && errno != EPIPE){
        perror("dispatcher: write reply");
    }

    close(client_fd);
}

void dispatcher_run(int fifo_fd, int listen_fd){

    /*accumulates messages from fifofd, x2 the MAX_LINE to hold mulitple messages*/
    char acc[2 * (MAX_LINE + 1)];

    /* how many bytes of acc are currently filled */
    size_t used = 0;

    /*pfd[0] = the FIFO (log lines in)
      pfd[1] = the listen socket (logctl connecting)*/
    struct pollfd pfd[2];
    pfd[0].fd = fifo_fd;
    pfd[0].events = POLLIN;
    pfd[1].fd = listen_fd;
    pfd[1].events = POLLIN;

    while(!g_shutdown){
        pfd[0].revents = 0;
        pfd[1].revents = 0;

        /* 200 ms timeout so the signal flags get checked a few times a
         * second even when the FIFO is completely idle. */
        int r = poll(pfd, 2, 200);

        if(r < 0){
            if(errno == EINTR){
                continue;          /* a signal landed - not an error */
            }
            perror("dispatcher: poll");
            break;
        }

        /*re-reads rules.conf so new messages route by the updated rules*/
        if(g_reload){
            int n = rules_reload(RULES_PATH);
            if(n < 0){
                fprintf(stderr, "logd: SIGHUP - reload failed, keeping old rules\n");
            } else {
                fprintf(stderr, "logd: SIGHUP - reloaded %d rules\n", n);
            }

            g_reload = 0;
        }
        if(g_shutdown){
            break;
        }

        if(r == 0){
            continue;
        }

        /*a logctl is waiting in the backlog - accept it, answer it, hang up*/
        if(pfd[1].revents & POLLIN){
            serve_client(listen_fd);
        }

        /*Read the log messages and put in queue*/
        if(pfd[0].revents & POLLIN){

            /*Oversized message line check*/
            if(used == sizeof(acc)){
                acc[sizeof(acc) - 1] = '\0';
                fprintf(stderr, "dispatcher: oversized line truncated\n");
                queue_push(&g_queue, acc);
                used = 0;
            }

            ssize_t n = read(pfd[0].fd, acc + used, sizeof(acc) - used);

            if(n < 0 && errno == EINTR){
                n = read(pfd[0].fd, acc + used, sizeof(acc) - used);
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
