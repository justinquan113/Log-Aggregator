
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>

#include "common.h"

int main(void) {

    if (mkfifo(FIFO_PATH, 0666) == -1 && errno != EEXIST) {
        perror("mkfifo");
        return EXIT_FAILURE;
    }

    printf("Test reader waiting for producer...\n");

    int fifo_fd = open(FIFO_PATH, O_RDONLY);

    if (fifo_fd == -1) {
        perror("open");
        unlink(FIFO_PATH);
        return EXIT_FAILURE;
    }

    int message_count = 0;
char buffer[MAX_LINE + 1];
ssize_t bytes_read;

while ((bytes_read = read(fifo_fd, buffer, MAX_LINE)) > 0) {

    buffer[bytes_read] = '\0';

    for (ssize_t i = 0; i < bytes_read; i++) {

        if (buffer[i] == '\n') {
            message_count++;
        }
    }

    printf("%s", buffer);
    fflush(stdout);
}

if (bytes_read == -1) {
    perror("read");
}

printf("\nTotal messages received: %d\n", message_count);
    close(fifo_fd);
    unlink(FIFO_PATH);

    printf("\nTest reader finished.\n");

    return EXIT_SUCCESS;
}
