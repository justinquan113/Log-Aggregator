#include "common.h"
#include "stdio.h"

int main(void){
    printf("WORKERS TEST\n");
    char *e1 = "WARN|auth|login failed";
    char *e2 = "INFO|test|hello";
    char *e3 = "garbage";
    queue_t q;
    queue_init(&q);
    
    pthread_t id1;
    pthread_create(&id1, NULL, worker_main, &q);
    queue_push(&q, e1);
    queue_push(&q, e2);
    queue_push(&q, e3);
    
    queue_shutdown(&q);
    pthread_join(id1, NULL);
    queue_destroy(&q);
    return 0;
}
