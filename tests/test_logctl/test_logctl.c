#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "common.h"

/* Include the functions being tested, without its main() */
#include "../../src/logctl/logctl.c"


/* Test counters */

int passed = 0;
int total = 0;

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


/* =========================================
   TEST 1: send_command()
   ========================================= */

void test_send_command(void)
{
    int sockets[2];

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == -1) {
        report_test("send_command socketpair", 0);
        return;
    }

    const char message[] = "status\n";

    int result = send_command(
        sockets[0],
        message,
        strlen(message)
    );

    char received[64] = {0};

    ssize_t bytes_received = recv(
        sockets[1],
        received,
        sizeof(received) - 1,
        0
    );

    int success =
        result == 0 &&
        bytes_received == (ssize_t)strlen(message) &&
        strcmp(received, message) == 0;

    report_test(
        "send_command sends complete message including newline",
        success
    );

    close(sockets[0]);
    close(sockets[1]);
}


/* =========================================
   TEST 2: recv_reply()
   ========================================= */

void test_recv_reply(void)
{
    int sockets[2];

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == -1) {
        report_test("recv_reply socketpair", 0);
        return;
    }

    const char response[] = "Command completed\nOK\n";

    /* Simulate the daemon sending a response */
    write(sockets[0], response, strlen(response));

    /* Signal the end of the response */
    shutdown(sockets[0], SHUT_WR);

    char received[REPLY_MAX + 1];

    int result = recv_reply(
        sockets[1],
        received,
        sizeof(received)
    );

    int success =
        result == 0 &&
        strcmp(received, response) == 0;

    report_test(
        "recv_reply recognizes OK response",
        success
    );

    close(sockets[0]);
    close(sockets[1]);
}


/* =========================================
   TEST 3: recv_reply() ERROR RESPONSE
   ========================================= */

void test_recv_error_reply(void)
{
    int sockets[2];

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == -1) {
        report_test("recv_reply error socketpair", 0);
        return;
    }

    const char response[] = "ERR Invalid command\n";

    write(sockets[0], response, strlen(response));
    shutdown(sockets[0], SHUT_WR);

    char received[REPLY_MAX + 1];

    int result = recv_reply(
        sockets[1],
        received,
        sizeof(received)
    );

    int success =
        result == 0 &&
        strcmp(received, response) == 0;

    report_test(
        "recv_reply recognizes ERR response",
        success
    );

    close(sockets[0]);
    close(sockets[1]);
}


/* =========================================
   TEST 4: get_command()
   ========================================= */

void test_get_command(void)
{
    int input_pipe[2];

    if (pipe(input_pipe) == -1) {
        report_test("get_command pipe", 0);
        return;
    }

    const char input[] = "status\n";

    write(input_pipe[1], input, strlen(input));
    close(input_pipe[1]);

    int original_stdin = dup(STDIN_FILENO);

    if (original_stdin == -1) {
        close(input_pipe[0]);
        report_test("get_command stdin backup", 0);
        return;
    }

    dup2(input_pipe[0], STDIN_FILENO);
    close(input_pipe[0]);

    char command[MAX_LINE + 2];

    int result = get_command(command, sizeof(command));

    /* Restore standard input */
    dup2(original_stdin, STDIN_FILENO);
    close(original_stdin);

    int success =
        result == 1 &&
        strcmp(command, "status") == 0;

    report_test(
        "get_command reads terminal input",
        success
    );
}


/* =========================================
   TEST 5: get_command() MAXIMUM INPUT
   ========================================= */

void test_maximum_input(void)
{
    int input_pipe[2];

    if (pipe(input_pipe) == -1) {
        report_test("maximum input pipe", 0);
        return;
    }

    /*
       Create an input containing exactly MAX_LINE characters,
       followed by a newline.
    */

    char input[MAX_LINE + 2];

    memset(input, 'A', MAX_LINE);

    input[MAX_LINE] = '\n';
    input[MAX_LINE + 1] = '\0';

    write(input_pipe[1], input, MAX_LINE + 1);
    close(input_pipe[1]);

    int original_stdin = dup(STDIN_FILENO);

    if (original_stdin == -1) {
        close(input_pipe[0]);
        report_test("maximum input stdin backup", 0);
        return;
    }

    dup2(input_pipe[0], STDIN_FILENO);
    close(input_pipe[0]);

    char command[MAX_LINE + 2];

    /*
       Use the same input limit intended for production:
       MAX_LINE characters plus room for the null terminator.
    */

    int result = get_command(command, MAX_LINE + 1);

    /* Restore standard input */
    dup2(original_stdin, STDIN_FILENO);
    close(original_stdin);

    int success =
        result == 1 &&
        strlen(command) == MAX_LINE &&
        command[MAX_LINE] == '\0';

    report_test(
        "get_command handles maximum-length input safely",
        success
    );
}


/* =========================================
   TEST 6: get_command() EMPTY INPUT LINE
   ========================================= */

void test_empty_input(void)
{
    int input_pipe[2];

    if (pipe(input_pipe) == -1) {
        report_test("empty input pipe", 0);
        return;
    }

    /*
       First line is empty.
       Second line contains a valid command.
    */

    const char input[] = "\nstatus\n";

    write(input_pipe[1], input, strlen(input));
    close(input_pipe[1]);

    int original_stdin = dup(STDIN_FILENO);

    if (original_stdin == -1) {
        close(input_pipe[0]);
        report_test("empty input stdin backup", 0);
        return;
    }

    dup2(input_pipe[0], STDIN_FILENO);
    close(input_pipe[0]);

    char command[MAX_LINE + 2];

    int result = get_command(command, sizeof(command));

    /* Restore standard input */
    dup2(original_stdin, STDIN_FILENO);
    close(original_stdin);

    int success =
        result == 1 &&
        strcmp(command, "status") == 0;

    report_test(
        "get_command skips empty input lines",
        success
    );
}


/* =========================================
   TEST 7: recv_reply() CLOSED CONNECTION
   ========================================= */

void test_closed_connection(void)
{
    int sockets[2];

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == -1) {
        report_test("closed connection socketpair", 0);
        return;
    }

    /*
       Close the sending side without sending a response.
       This simulates the daemon closing the connection.
    */

    shutdown(sockets[0], SHUT_WR);

    char received[REPLY_MAX + 1];

    int result = recv_reply(
        sockets[1],
        received,
        sizeof(received)
    );

    int success = result == -1;

    report_test(
        "recv_reply handles closed connection",
        success
    );

    close(sockets[0]);
    close(sockets[1]);
}


/* =========================================
   TEST 8: recv_reply() BUFFER TOO SMALL
   ========================================= */

void test_small_response_buffer(void)
{
    int sockets[2];

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == -1) {
        report_test("small buffer socketpair", 0);
        return;
    }

    const char response[] = "Command completed\nOK\n";

    write(sockets[0], response, strlen(response));
    shutdown(sockets[0], SHUT_WR);

    /*
       Deliberately provide a buffer that is too small
       to hold the complete response.
    */

    char received[8];

    int result = recv_reply(
        sockets[1],
        received,
        sizeof(received)
    );

    int success = result == -1;

    report_test(
        "recv_reply rejects insufficient response buffer",
        success
    );

    close(sockets[0]);
    close(sockets[1]);
}


/* =========================================
   TEST 9: send_command() BROKEN CONNECTION
   ========================================= */

void test_broken_connection(void)
{
    int sockets[2];

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == -1) {
        report_test("broken connection socketpair", 0);
        return;
    }

    /*
       Close the receiving side.
       Sending should fail without terminating the process
       through SIGPIPE.
    */

    close(sockets[1]);

    pid_t child = fork();

    if (child == -1) {
        close(sockets[0]);
        report_test("broken connection fork", 0);
        return;
    }

    if (child == 0) {

        const char message[] = "status\n";

        int result = send_command(
            sockets[0],
            message,
            strlen(message)
        );

        close(sockets[0]);

        /*
           The child succeeds only if send_command()
           returns an error normally instead of being
           terminated by SIGPIPE.
        */

        _exit(result == -1 ? EXIT_SUCCESS : EXIT_FAILURE);
    }

    close(sockets[0]);

    int status;

    int wait_result = waitpid(child, &status, 0);

    int success =
        wait_result == child &&
        WIFEXITED(status) &&
        WEXITSTATUS(status) == EXIT_SUCCESS;

    report_test(
        "send_command handles broken connection without SIGPIPE termination",
        success
    );
}


/* =========================================
   MAIN TEST RUNNER
   ========================================= */

int main(void)
{
    printf("\n===== TEST 1: send_command() =====\n");
    test_send_command();

    printf("\n===== TEST 2: recv_reply() =====\n");
    test_recv_reply();

    printf("\n===== TEST 3: recv_reply() ERROR RESPONSE =====\n");
    test_recv_error_reply();

    printf("\n===== TEST 4: get_command() =====\n");
    test_get_command();

    printf("\n===== TEST 5: get_command() MAXIMUM INPUT =====\n");
    test_maximum_input();

    printf("\n===== TEST 6: get_command() EMPTY INPUT =====\n");
    test_empty_input();

    printf("\n===== TEST 7: recv_reply() CLOSED CONNECTION =====\n");
    test_closed_connection();

    printf("\n===== TEST 8: recv_reply() SMALL BUFFER =====\n");
    test_small_response_buffer();

    printf("\n===== TEST 9: send_command() BROKEN CONNECTION =====\n");
    test_broken_connection();

    printf("\n===== FINAL RESULTS =====\n");

    printf("Tests passed: %d/%d\n", passed, total);
    printf("Tests failed: %d\n", total - passed);

    return passed == total ? EXIT_SUCCESS : EXIT_FAILURE;
}
