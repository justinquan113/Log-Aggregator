#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>



int run_command(char* reps_string, int num_producers, long long expected_msg) {
    

        if (reps_string == NULL || num_producers <= 0) {
            printf("Invalid producer arguments\n");
            return EXIT_FAILURE;
        }
        
        int successful_producers = 0;
        int created_producers = 0;
        int failed_producers = 0;
        int all_succeeded = 1;
        struct timespec start_time;
        struct timespec end_time;

        pid_t child_pids[num_producers];

        if (clock_gettime(CLOCK_MONOTONIC, &start_time) == -1) {
            perror("clock_gettime start");
            return EXIT_FAILURE;
        }

        for (int i = 0; i < num_producers; i++) {
            pid_t pid = fork();

            if (pid < 0) {
                perror("fork");
                all_succeeded = 0;
                break;
            }

            if (pid == 0) {
                char *producer_argv[] = { "./producer", reps_string, NULL };
                execv("./producer", producer_argv);
                perror("execv");
                _exit(127);
            }

        else {
            child_pids[created_producers] = pid;
            created_producers++;
        }
    }


    for (int i = 0; i < created_producers; i++) {

        int status;
        pid_t result;

        /* Checks if child is interrupted by signal  */
        do {
            result = waitpid(child_pids[i], &status, 0);

        } while (result == -1 && errno == EINTR);

        /* Checks if waitpid failed due to other reason than signals*/
        if (result == -1) {
            perror("waitpid");
            failed_producers++;
            all_succeeded = 0;
            continue;
        }


        /* Check how child terminated */
        if (WIFEXITED(status)) {

            int exit_code = WEXITSTATUS(status);

            if (exit_code == 127) {
                failed_producers++;
                all_succeeded = 0;
                printf("Child %d failed with exit code %d\n", child_pids[i], exit_code);
            }
            else if (exit_code == 0) {
                successful_producers++;
            }
            else {
                failed_producers++;
                all_succeeded = 0;
                printf("Child %d exited with code %d\n", child_pids[i], exit_code);
            }

        }

        /* Check if child was terminated by a signal */
        else if (WIFSIGNALED(status)) {

            failed_producers++;
            all_succeeded = 0;

            int signal_num = WTERMSIG(status);

            printf("Child %d was terminated by a signal %d\n",
                child_pids[i], signal_num);

        }
    }

    if (clock_gettime(CLOCK_MONOTONIC, &end_time) == -1) {
        perror("clock_gettime end");
        return EXIT_FAILURE;
    }
    double elapsed_time = (double) (end_time.tv_sec - start_time.tv_sec) + (double)(end_time.tv_nsec - start_time.tv_nsec) / 1000000000.0;

    printf("\nProducer results:\n");
    printf("Successful producers: %d\n", successful_producers);
    printf("Failed producers: %d\n", failed_producers);

    if (all_succeeded &&
        successful_producers == num_producers) {

        printf("All producers completed successfully.\n");
        printf("Expected messages: %lld\n", expected_msg);

    }
    else {

        printf("Producer run was unsuccessful.\n");
        printf("Expected messages: %lld\n", expected_msg);
    }

    printf("Elapsed time: %.3f seconds\n", elapsed_time);

    if (all_succeeded && successful_producers == num_producers) {
        return EXIT_SUCCESS;
    }

    return EXIT_FAILURE;
}
