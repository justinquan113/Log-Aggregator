#include "common.h"
#include "stdio.h"

int main(void){
    printf("TEST CASES:\n");
    char *e1 = "WARN|auth|login failed";
    char *e2 = "INFO|test|hello";
    char *e3 = "garbage";
    printf("%s\n", e1);
    printf("%s\n", e2);
    printf("%s\n", e3);
    printf("\n");
    if(rules_init(RULES_PATH) < 0){
        fprintf(stderr, "rules_init failed on %s\n", RULES_PATH);
        return 1;
    }
    if(output_init() < 0){
        perror("output_init");
        return 1;
    }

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

    output_close_all();

    printf("\ncheck routing with:  cat logs/*.log\n");
    printf("expected: auth.log has the WARN line, all.log has the INFO line\n");
    return 0;
}
