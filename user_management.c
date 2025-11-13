#include "common.h"

// Initialize shared memory for user registry
int init_shared_memory() {
    // Create or open shared memory
    g_shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (g_shm_fd == -1) {
        perror("shm_open");
        return -1;
    }

    // Set size of shared memory
    if (ftruncate(g_shm_fd, sizeof(UserRegistry)) == -1) {
        perror("ftruncate");
        return -1;
    }

    // Map shared memory
    g_registry = (UserRegistry *)mmap(NULL, sizeof(UserRegistry), 
                                       PROT_READ | PROT_WRITE, 
                                       MAP_SHARED, g_shm_fd, 0);
    if (g_registry == MAP_FAILED) {
        perror("mmap");
        return -1;
    }

    return 0;
}

// Register user in shared memory
int register_user(const char *user_id) {
    if (g_registry == NULL) {
        fprintf(stderr, "Registry not initialized\n");
        return -1;
    }

    // Check if user already exists
    for (int i = 0; i < MAX_USERS; i++) {
        if (g_registry->users[i].active && 
            strcmp(g_registry->users[i].user_id, user_id) == 0) {
            fprintf(stderr, "User %s already registered\n", user_id);
            return -1;
        }
    }

    // Find empty slot
    for (int i = 0; i < MAX_USERS; i++) {
        if (!g_registry->users[i].active) {
            strncpy(g_registry->users[i].user_id, user_id, MAX_USER_ID_LEN - 1);
            snprintf(g_registry->users[i].queue_name, MAX_QUEUE_NAME, "/queue_%s", user_id);
            g_registry->users[i].active = 1;
            
            // Atomically increment user count
            __sync_fetch_and_add(&g_registry->user_count, 1);
            
            printf("Registered as %s\n", user_id);
            printf("Message queue: %s\n", g_registry->users[i].queue_name);
            return 0;
        }
    }

    fprintf(stderr, "Maximum users reached\n");
    return -1;
}

// Unregister user from shared memory
void unregister_user(const char *user_id) {
    if (g_registry == NULL) return;

    for (int i = 0; i < MAX_USERS; i++) {
        if (g_registry->users[i].active && 
            strcmp(g_registry->users[i].user_id, user_id) == 0) {
            g_registry->users[i].active = 0;
            __sync_fetch_and_sub(&g_registry->user_count, 1);
            printf("Unregistered user %s\n", user_id);
            return;
        }
    }
}

// Get list of active users
void get_active_users(char *output, size_t max_len) {
    if (g_registry == NULL) {
        strncpy(output, "None", max_len);
        return;
    }

    output[0] = '\0';
    int first = 1;
    
    for (int i = 0; i < MAX_USERS; i++) {
        if (g_registry->users[i].active) {
            if (!first) {
                strncat(output, ", ", max_len - strlen(output) - 1);
            }
            strncat(output, g_registry->users[i].user_id, max_len - strlen(output) - 1);
            first = 0;
        }
    }
    
    if (output[0] == '\0') {
        strncpy(output, "None", max_len);
    }
}

// Get count of active users
int get_user_count() {
    if (g_registry == NULL) return 0;
    return g_registry->user_count;
}

// Cleanup shared memory
void cleanup_shared_memory() {
    if (g_registry != NULL) {
        munmap(g_registry, sizeof(UserRegistry));
        g_registry = NULL;
    }
    
    if (g_shm_fd != -1) {
        close(g_shm_fd);
        g_shm_fd = -1;
    }
}
