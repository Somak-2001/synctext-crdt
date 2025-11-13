#include "common.h"

// Get current timestamp in milliseconds
long get_timestamp() {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

// Clear terminal screen
void clear_screen() {
    printf("\033[2J\033[H");
    fflush(stdout);
}

// Print update object details
void print_update(UpdateObject *update) {
    const char *op_name;
    switch (update->op_type) {
        case OP_INSERT:
            op_name = "INSERT";
            break;
        case OP_DELETE:
            op_name = "DELETE";
            break;
        case OP_REPLACE:
            op_name = "REPLACE";
            break;
        default:
            op_name = "UNKNOWN";
    }

    printf("Change detected: Line %d, columns %d-%d, \"%s\" → \"%s\" [%s by %s]\n",
           update->line_number, update->col_start, update->col_end,
           update->old_content, update->new_content, op_name, update->user_id);
}
