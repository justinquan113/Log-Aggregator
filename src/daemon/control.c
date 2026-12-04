#include "common.h"

#include <stdio.h>

int control_handle(const char *cmd, char *reply, size_t reply_sz) {
    (void)cmd;
    if (reply && reply_sz > 0) {
        snprintf(reply, reply_sz, "ERR not implemented yet\n");
    }
    return -1;
}
