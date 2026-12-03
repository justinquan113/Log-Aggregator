#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>

#include "common.h"
#include "harness.h"

#define TEST_TIMEOUT 30
#define MAX_TEST_LINE 512

static int tests_passed = 0;
static int tests_failed = 0;


/* ---------------------------------------------------------
   Test reporting
   --------------------------------------------------------- */

void report_test(const char *test_name, int passed)
{
    if (passed) {
        printf("[PASS] %s\n", test_name);
        tests_passed++;
    } else {
        printf("[FAIL] %s\n", test_name);
        tests_failed++;
    }
}


/* ---------------------------------------------------------
   FIFO reader

   Reads messages from the FIFO and saves them to a file.
   The reader runs in a separate child process.
   --------------------------------------------------------- */

void fifo_reader(const char *output_file)
{
    int fifo_fd = open(FIFO_PATH, O_RDONLY);

    if (fifo_fd == -1) {
        perror("Reader: open FIFO");
        _exit(1);
    }

    FILE *output = fopen(output_file, "w");

    if (output == NULL) {
        perror("Reader: fopen output file");
        close(fifo_fd);
        _exit(1);
    }

    char buffer[1024];
    ssize_t bytes_read;

    while ((bytes_read = read(fifo_fd, buffer, sizeof(buffer))) > 0) {
        size_t bytes_written = fwrite(buffer, 1, (size_t)bytes_read, output);

        if (bytes_written != (size_t)bytes_read) {
            perror("Reader: fwrite");
            fclose(output);
            close(fifo_fd);
            _exit(1);
        }
    }

    if (bytes_read == -1) {
        perror("Reader: read");
        fclose(output);
        close(fifo_fd);
        _exit(1);
    }

    fclose(output);
    close(fifo_fd);

    _exit(0);
}


/* ---------------------------------------------------------
   Count messages in the output file

   Each log message should end with a newline.
   --------------------------------------------------------- */

int count_messages(const char *filename)
{
    FILE *file = fopen(filename, "r");

    if (file == NULL) {
        perror("fopen message file");
        return -1;
    }

    int count = 0;
    int character;

    while ((character = fgetc(file)) != EOF) {
        if (character == '\n') {
            count++;
        }
    }

    fclose(file);

    return count;
}


/* ---------------------------------------------------------
   Validate received messages

   Expected message format:

       SEVERITY|source|message

   This checks that each received line has the expected
   structure and a recognized severity.
   --------------------------------------------------------- */

int validate_messages(const char *filename, int expected_messages)
{
    FILE *file = fopen(filename, "r");

    if (file == NULL) {
        perror("fopen validation file");
        return 0;
    }

    char line[MAX_TEST_LINE];
    int valid_messages = 0;

    while (fgets(line, sizeof(line), file) != NULL) {

        /* Every message must end with a newline. */
        if (strchr(line, '\n') == NULL) {
            fclose(file);
            return 0;
        }

        /* Remove newline before checking the fields. */
        line[strcspn(line, "\n")] = '\0';

        char *severity = strtok(line, "|");
        char *source = strtok(NULL, "|");
        char *message = strtok(NULL, "|");

        if (severity == NULL || source == NULL || message == NULL) {
            fclose(file);
            return 0;
        }

        int valid_severity =
            strcmp(severity, "DEBUG") == 0 ||
            strcmp(severity, "INFO") == 0 ||
            strcmp(severity, "WARN") == 0 ||
            strcmp(severity, "ERROR") == 0;

        if (!valid_severity || strlen(source) == 0 || strlen(message) == 0) {
            fclose(file);
            return 0;
        }

        valid_messages++;
    }

    fclose(file);

    return valid_messages == expected_messages;
}


/* ---------------------------------------------------------
   Run a concurrent producer test

   1. Create the FIFO.
   2. Start the FIFO reader.
   3. Start the requested number of producers.
   4. Wait for the reader to finish.
   5. Check the number and structure of messages.
   --------------------------------------------------------- */

int run_concurrent_test(
    char *reps_string,
    int num_producers,
    long long expected_messages,
    const char *test_name
)
{
    /* Remove leftovers from a previous test. */
    unlink(FIFO_PATH);

    const char *output_file = "test_producer_output.txt";
    unlink(output_file);

    /* Create the FIFO. */
    if (mkfifo(FIFO_PATH, 0666) == -1) {
        perror("mkfifo");

        report_test(test_name, 0);
        return 0;
    }

    /* Start the FIFO reader process. */
    pid_t reader_pid = fork();

    if (reader_pid == -1) {
        perror("fork reader");
        unlink(FIFO_PATH);

        report_test(test_name, 0);
        return 0;
    }

    if (reader_pid == 0) {
        fifo_reader(output_file);
    }

    /*
       Start all producers using run_command().

       run_command() is implemented in harness.c.
       It forks and execs the producer processes.
    */
    int producer_status =
        run_command(reps_string, num_producers, expected_messages);

    int producers_succeeded = (producer_status == 0);
    /* Wait for the reader process. */
    int reader_status;
    pid_t wait_result;

    do {
        wait_result = waitpid(reader_pid, &reader_status, 0);
    } while (wait_result == -1 && errno == EINTR);

    int reader_succeeded =
        wait_result != -1 &&
        WIFEXITED(reader_status) &&
        WEXITSTATUS(reader_status) == 0;

    /* Count the messages received. */
    int actual_messages = count_messages(output_file);

    int correct_count = actual_messages == expected_messages;

    /* Validate the message format. */
    int valid_format =
        actual_messages >= 0 &&
        validate_messages(output_file, (int)expected_messages);

    int passed =
        producers_succeeded &&
        reader_succeeded &&
        correct_count &&
        valid_format;

    if (!reader_succeeded) {
        printf("Reader process failed.\n");
    }

    if (!correct_count) {
        printf("Expected %lld messages, received %d.\n",
               expected_messages, actual_messages);
    }

    if (!valid_format) {
        printf("One or more received messages had an invalid format.\n");
    }

    report_test(test_name, passed);

    /* Clean up test files and FIFO. */
    unlink(FIFO_PATH);
    unlink(output_file);

    return passed;
}


/* ---------------------------------------------------------
   Main test cases
   --------------------------------------------------------- */

int main(void)
{
    printf("\n====================================\n");
    printf("       CONCURRENT PRODUCER TESTS\n");
    printf("====================================\n\n");

    /*
       Test 1:
       2 producers, each sending 5 messages.
       Expected total: 2 * 5 = 10 messages.
    */
    run_concurrent_test(
        "5",
        2,
        10,
        "2 concurrent producers x 5 messages"
    );

    /*
       Test 2:
       5 producers, each sending 5 messages.
       Expected total: 5 * 5 = 25 messages.
    */
    run_concurrent_test(
        "5",
        5,
        25,
        "5 concurrent producers x 5 messages"
    );

    /*
       Test 3:
       10 producers, each sending 100 messages.
       Expected total: 10 * 100 = 1000 messages.
    */
    run_concurrent_test(
        "100",
        10,
        1000,
        "10 concurrent producers x 100 messages"
    );

    /* Print final results. */
    printf("\n====================================\n");
    printf("             TEST RESULTS\n");
    printf("====================================\n");

    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);
    printf("Total:  %d\n", tests_passed + tests_failed);

    printf("====================================\n");

    return tests_failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
