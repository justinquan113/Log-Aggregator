#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>

#include "common.h"

#define TEST_MESSAGES 5
#define TEST_OUTPUT "/tmp/producer_test_output.txt"
#define TEST_BUFFER_SIZE 4096

int passed = 0;
int total = 0;

/* -----------------------------------------
   Test reporting
   ----------------------------------------- */

void report_test(const char *name, int success)
{
    total++;

    if (success) {
        printf("PASS: %s\n", name);
        passed++;
    } else {
        printf("FAIL: %s\n", name);
    }
}

/* -----------------------------------------
   Wait for a child process
   ----------------------------------------- */

int wait_for_child(pid_t pid)
{
    int status;
    pid_t result;

    do {
        result = waitpid(pid, &status, 0);
    } while (result == -1 && errno == EINTR);

    if (result == -1) {
        perror("waitpid");
        return -1;
    }

    if (!WIFEXITED(status)) {
        return -1;
    }

    return WEXITSTATUS(status);
}

/* -----------------------------------------
   Run producer as a child process
   ----------------------------------------- */

int run_producer(const char *argument)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {

        char *args[] = {
            "./producer",
            (char *)argument,
            NULL
        };

        execv("./producer", args);

        perror("execv");
        _exit(127);
    }

    int exit_code = wait_for_child(pid);

    if (exit_code == 127 || exit_code == -1) {
        return -1;
    }

    return exit_code;
}

/* -----------------------------------------
   Run producer with extra arguments
   ----------------------------------------- */

int run_producer_extra_args(void)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {

        char *args[] = {
            "./producer",
            "5",
            "extra",
            NULL
        };

        execv("./producer", args);

        perror("execv");
        _exit(127);
    }

    int exit_code = wait_for_child(pid);

    if (exit_code == 127 || exit_code == -1) {
        return -1;
    }

    return exit_code;
}

/* -----------------------------------------
   TEST 1: Argument validation
   ----------------------------------------- */

void test_arguments(void)
{
    printf("\n===== TEST 1: Argument validation =====\n");

    report_test(
        "rejects missing message count",
        run_producer(NULL) == EXIT_FAILURE
    );

    report_test(
        "rejects zero",
        run_producer("0") == EXIT_FAILURE
    );

    report_test(
        "rejects negative number",
        run_producer("-5") == EXIT_FAILURE
    );

    report_test(
        "rejects alphabetic input",
        run_producer("abc") == EXIT_FAILURE
    );

    report_test(
        "rejects partially numeric input",
        run_producer("5abc") == EXIT_FAILURE
    );

    report_test(
        "rejects decimal input",
        run_producer("2.5") == EXIT_FAILURE
    );

    report_test(
        "rejects integer overflow",
        run_producer("999999999999999999999999999999")
            == EXIT_FAILURE
    );

    report_test(
        "rejects empty argument",
        run_producer("") == EXIT_FAILURE
    );

    report_test(
        "rejects extra command-line arguments",
        run_producer_extra_args() == EXIT_FAILURE
    );
}

/* -----------------------------------------
   TEST 2: FIFO opening
   ----------------------------------------- */

void test_fifo_opening(void)
{
    printf("\n===== TEST 2: FIFO opening =====\n");

    struct stat fifo_info;

    if (lstat(FIFO_PATH, &fifo_info) == 0) {
        printf("Cannot test: FIFO already exists at %s\n", FIFO_PATH);
        printf("Stop the daemon and remove the test FIFO before continuing.\n");
        return;
    }

    report_test(
        "fails when FIFO does not exist",
        run_producer("1") == EXIT_FAILURE
    );
}

/* -----------------------------------------
   Run producer and collect FIFO messages
   ----------------------------------------- */

int run_fifo_test(const char *message_count, int *reader_success)
{
    *reader_success = 0;

    struct stat fifo_info;

    if (lstat(FIFO_PATH, &fifo_info) == 0) {
        printf("Cannot test: FIFO already exists at %s\n", FIFO_PATH);
        return -1;
    }

    if (mkfifo(FIFO_PATH, 0600) == -1) {
        perror("mkfifo");
        return -1;
    }

    pid_t reader_pid = fork();

    if (reader_pid < 0) {
        perror("fork");
        unlink(FIFO_PATH);
        return -1;
    }

    if (reader_pid == 0) {

        /* Prevent the reader from waiting forever */
        alarm(10);

        int fd = open(FIFO_PATH, O_RDONLY);

        if (fd == -1) {
            perror("reader open");
            _exit(1);
        }

        char buffer[TEST_BUFFER_SIZE];
        size_t total_bytes = 0;

        while (1) {

            if (total_bytes >= sizeof(buffer) - 1) {
                close(fd);
                _exit(1);
            }

            ssize_t bytes = read(
                fd,
                buffer + total_bytes,
                sizeof(buffer) - total_bytes - 1
            );

            if (bytes == 0) {
                break;
            }

            if (bytes < 0) {
                if (errno == EINTR) {
                    continue;
                }

                perror("read");
                close(fd);
                _exit(1);
            }

            total_bytes += (size_t)bytes;
        }

        buffer[total_bytes] = '\0';

        FILE *output = fopen(TEST_OUTPUT, "w");

        if (output == NULL) {
            perror("fopen");
            close(fd);
            _exit(1);
        }

        if (fwrite(buffer, 1, total_bytes, output) != total_bytes) {
            fclose(output);
            close(fd);
            _exit(1);
        }

        if (fclose(output) != 0) {
            close(fd);
            _exit(1);
        }

        close(fd);

        alarm(0);
        _exit(0);
    }

    /* Parent runs producer */
    int producer_result = run_producer(message_count);

    int reader_result = wait_for_child(reader_pid);

    *reader_success = (reader_result == EXIT_SUCCESS);

    /* Remove FIFO created by this test */
    unlink(FIFO_PATH);

    return producer_result;
}

/* -----------------------------------------
   TEST 3: FIFO message writing
   ----------------------------------------- */

void test_single_message(void)
{
    printf("\n===== TEST 3: Single message test =====\n");

    int reader_success = 0;

    int producer_result = run_fifo_test("1", &reader_success);

    report_test(
        "accepts a message count of one",
        producer_result == EXIT_SUCCESS
    );

    report_test(
        "reader receives the single message",
        reader_success
    );
}

void test_fifo_writing(void)
{
    printf("\n===== TEST 4: FIFO message writing =====\n");

    int reader_success = 0;

    int producer_result = run_fifo_test("5", &reader_success);

    report_test(
        "producer successfully sends five messages",
        producer_result == EXIT_SUCCESS
    );

    report_test(
        "FIFO reader receives data successfully",
        reader_success
    );
}

/* -----------------------------------------
   TEST 5: Message count and format
   ----------------------------------------- */

void test_received_messages(void)
{
    printf("\n===== TEST 5: Received message validation =====\n");

    FILE *file = fopen(TEST_OUTPUT, "r");

    if (file == NULL) {
        report_test("received message file exists", 0);
        return;
    }

    report_test("received message file exists", 1);

    char line[MAX_LINE + 1];

    int line_count = 0;
    int valid_lines = 0;
    int newline_count = 0;
    int valid_lengths = 0;

    while (fgets(line, sizeof(line), file) != NULL) {

        line_count++;

        size_t length = strlen(line);

        /* Check message severity and source */
        if (
            strncmp(line, "DEBUG|auth|", 11) == 0 ||
            strncmp(line, "INFO|auth|", 10) == 0 ||
            strncmp(line, "WARN|auth|", 10) == 0 ||
            strncmp(line, "ERROR|auth|", 11) == 0
        ) {
            valid_lines++;
        }

        /* Check newline termination */
        if (length > 0 && line[length - 1] == '\n') {
            newline_count++;
        }

        /* Check maximum message length */
        if (length <= MAX_LINE) {
            valid_lengths++;
        }
    }

    fclose(file);

    report_test(
        "exactly five messages were received",
        line_count == TEST_MESSAGES
    );

    report_test(
        "all messages have a valid severity and source",
        valid_lines == TEST_MESSAGES
    );

    report_test(
        "all messages end with a newline",
        newline_count == TEST_MESSAGES
    );

    report_test(
        "all messages respect MAX_LINE",
        valid_lengths == TEST_MESSAGES
    );
}

/* -----------------------------------------
   MAIN TEST RUNNER
   ----------------------------------------- */

int main(void)
{
    printf("\n===== PRODUCER TESTS =====\n");

    unlink(TEST_OUTPUT);

    test_arguments();
    test_fifo_opening();
    test_single_message();
    test_fifo_writing();
    test_received_messages();

    printf("\n===== FINAL RESULTS =====\n");

    printf("Tests passed: %d/%d\n", passed, total);
    printf("Tests failed: %d\n", total - passed);

    unlink(TEST_OUTPUT);

    return passed == total ? EXIT_SUCCESS : EXIT_FAILURE;
}
