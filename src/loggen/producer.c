#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <limits.h>
#include <fcntl.h>
#include <errno.h>

#include "log_defs.h"
#include "common.h"

/* Notes
    - Need to allow for comments to occur
    - Need to figure out %s and %d for messages
*/

const char *severity_translations[] = {
    "DEBUG",
    "INFO",
    "WARN",
    "ERROR"
};


int main(int argc, char* argv[]) {

    if (argc != 2) {
        printf("Usage: %s <message_count>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *endptr;
    errno = 0;

    long num_logs = strtol(argv[1], &endptr, 10);

    if (errno == ERANGE || endptr == argv[1] || *endptr != '\0' || num_logs <= 0) {

        printf("Error: Message count must be a positive integer.\n");
        return EXIT_FAILURE;
    }


    int fifo_fd = open(FIFO_PATH, O_WRONLY);
    if (fifo_fd == -1) {
        perror("open");
        return EXIT_FAILURE;
    }

    char log_buffer[MAX_LINE + 1];

    for (long i = 0; i < num_logs; i++) {

        int log_id = rand() % EVENT_COUNT;

        level_t level = event_levels[log_id];

        if (level < LVL_DEBUG || level > LVL_ERROR) {
            printf("Invalid event severity\n");
            close(fifo_fd);
            return EXIT_FAILURE;
        }

        const char *severity = severity_translations[event_levels[log_id]];
        const char *format = event_formats[log_id];

        /* At the moment, the messages is formatted accordingling but %s' will be in message */
        /* Formats the message */
        int length = snprintf(log_buffer, sizeof(log_buffer), "%s|auth|%s\n", severity, format);

        if (length < 0 || length > MAX_LINE || length > PIPE_BUF) {
            printf("Message exceeds allowed size\n");
            close(fifo_fd);
            return EXIT_FAILURE;
        }

        ssize_t bytes_written;

        /* Checks if write fails, due to issues as in buffer being full */
        do {
            bytes_written = write(fifo_fd, log_buffer, length);
        } while (bytes_written == -1 && errno == EINTR);

        if (bytes_written == -1) {
            perror("write");
            close(fifo_fd);
            return EXIT_FAILURE;
        }

        if (bytes_written != length) {
            printf("Error: Incomplete write to FIFO.\n");
            close(fifo_fd);
            return EXIT_FAILURE;
        }
    }

      
    close(fifo_fd);

    return 0;
}
