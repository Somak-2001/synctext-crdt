#include "common.h"

// Initialize message queue for this user
int init_message_queue(const char *queue_name) {
    struct mq_attr attr;
    attr.mq_flags = 0;
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = sizeof(UpdateObject);
    attr.mq_curmsgs = 0;

    // Remove existing queue if any
    mq_unlink(queue_name);

    // Create new message queue
    g_mq = mq_open(queue_name, O_CREAT | O_RDWR | O_NONBLOCK, 0666, &attr);
    if (g_mq == (mqd_t)-1) {
        perror("mq_open");
        return -1;
    }

    printf("Message queue created: %s\n", queue_name);
    return 0;
}

// Cleanup message queue
void cleanup_message_queue() {
    if (g_mq != (mqd_t)-1) {
        mq_close(g_mq);
        mq_unlink(g_queue_name);
        g_mq = (mqd_t)-1;
    }
}

// Send update to a specific queue
int send_update(const char *target_queue, UpdateObject *update) {
    mqd_t target_mq = mq_open(target_queue, O_WRONLY | O_NONBLOCK);
    if (target_mq == (mqd_t)-1) {
        // Queue might not exist yet, silently ignore
        return -1;
    }

    int result = mq_send(target_mq, (char *)update, sizeof(UpdateObject), 0);
    mq_close(target_mq);
    
    return result;
}

// Receive update from own queue
int receive_update(UpdateObject *update) {
    ssize_t bytes_read = mq_receive(g_mq, (char *)update, sizeof(UpdateObject), NULL);
    if (bytes_read == -1) {
        if (errno != EAGAIN) {
            perror("mq_receive");
        }
        return -1;
    }
    return 0;
}

// Broadcast updates to all other users
void broadcast_updates(OperationBuffer *buffer) {
    if (buffer->count == 0) {
        return;
    }

    printf("\n[Broadcasting %d operations to other users]\n", buffer->count);

    // Get all active users
    for (int i = 0; i < MAX_USERS; i++) {
        if (g_registry->users[i].active && 
            strcmp(g_registry->users[i].user_id, g_user_id) != 0) {
            
            // Send each operation
            for (int j = 0; j < buffer->count; j++) {
                if (send_update(g_registry->users[i].queue_name, 
                               &buffer->operations[j]) == 0) {
                    printf("  -> Sent to %s\n", g_registry->users[i].user_id);
                }
            }
        }
    }

    // Note: Buffer is NOT cleared here - it will be cleared after merging
    // This ensures local operations are included in the merge process
}
