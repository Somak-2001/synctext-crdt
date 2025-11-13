#include "common.h"

// Global variables
char g_user_id[MAX_USER_ID_LEN];
char g_doc_filename[256];
char g_queue_name[MAX_QUEUE_NAME];
mqd_t g_mq = (mqd_t)-1;
UserRegistry *g_registry = NULL;
int g_shm_fd = -1;
Document g_current_doc;
Document g_old_doc;
Document g_baseline_doc;  // Baseline before local operations
OperationBuffer g_local_buffer = {.count = 0};
OperationBuffer g_received_buffer = {.count = 0};
volatile sig_atomic_t g_running = 1;
long g_last_mtime = 0;
int g_has_baseline = 0;  // Track if we have a valid baseline

// Signal handler for graceful shutdown
void signal_handler(int signum) {
    (void)signum; // Suppress unused parameter warning
    g_running = 0;
}

// Listener thread function
void* listener_thread(void *arg) {
    (void)arg; // Suppress unused parameter warning
    printf("[Listener thread started]\n");
    
    UpdateObject update;
    
    while (g_running) {
        // Try to receive update
        if (receive_update(&update) == 0) {
            // Add to received buffer
            if (g_received_buffer.count < MAX_OPERATIONS) {
                g_received_buffer.operations[g_received_buffer.count++] = update;
                
                printf("\n[Received update from %s]\n", update.user_id);
                print_update(&update);
                
                // If buffer is full, trigger merge
                if (g_received_buffer.count >= MAX_OPERATIONS) {
                    printf("\n[Received buffer full, triggering merge]\n");
                    
                    // Merge ALL operations (local + received) starting from baseline
                    memcpy(&g_current_doc, &g_baseline_doc, sizeof(Document));
                    merge_updates(&g_local_buffer, &g_received_buffer, &g_current_doc);
                    
                    // Save and display updated document
                    save_document(&g_current_doc, g_doc_filename);
                    
                    // Update tracking to prevent detecting our own write
                    memcpy(&g_old_doc, &g_current_doc, sizeof(Document));
                    memcpy(&g_baseline_doc, &g_current_doc, sizeof(Document));
                    g_last_mtime = get_file_mtime(g_doc_filename);
                    
                    display_document(&g_current_doc, g_doc_filename);
                }
            }
        }
        
        usleep(100000); // Sleep 100ms
    }
    
    printf("[Listener thread stopped]\n");
    return NULL;
}

// Main monitoring loop
void monitor_and_sync() {
    pthread_t listener_tid;
    
    // Start listener thread
    if (pthread_create(&listener_tid, NULL, listener_thread, NULL) != 0) {
        perror("pthread_create");
        return;
    }
    
    // Load initial document
    load_document(&g_old_doc, g_doc_filename);
    memcpy(&g_current_doc, &g_old_doc, sizeof(Document));
    memcpy(&g_baseline_doc, &g_old_doc, sizeof(Document));
    g_has_baseline = 1;
    
    // Display initial state
    display_document(&g_current_doc, g_doc_filename);
    
    g_last_mtime = get_file_mtime(g_doc_filename);
    
    while (g_running) {
        sleep(MONITOR_INTERVAL);
        
        // Check if file was modified
        long current_mtime = get_file_mtime(g_doc_filename);
        
        if (current_mtime != g_last_mtime && current_mtime != 0) {
            printf("\n[File modification detected]\n");
            
            // Load new document
            Document new_doc;
            if (load_document(&new_doc, g_doc_filename) == 0) {
                // Save baseline before first local operation in this batch
                if (g_local_buffer.count == 0 && g_has_baseline) {
                    memcpy(&g_baseline_doc, &g_old_doc, sizeof(Document));
                }
                
                // Detect changes from the last seen state (g_old_doc) to new state
                // This ensures we only detect the delta, not cumulative changes
                int ops_before = g_local_buffer.count;
                detect_changes(&g_old_doc, &new_doc, &g_local_buffer);
                int new_ops = g_local_buffer.count - ops_before;
                
                // Print detected changes
                printf("Detected %d new operations (buffer total: %d)\n", 
                       new_ops, g_local_buffer.count);
                for (int i = ops_before; i < g_local_buffer.count; i++) {
                    print_update(&g_local_buffer.operations[i]);
                }
                
                // Update g_old_doc to current state to track incremental changes
                memcpy(&g_old_doc, &new_doc, sizeof(Document));
                
                // If buffer is full, broadcast and merge
                if (g_local_buffer.count >= MAX_OPERATIONS) {
                    printf("\n[Local buffer full, triggering merge]\n");
                    
                    // Broadcast to other users
                    broadcast_updates(&g_local_buffer);
                    
                    // Check if we have received operations to merge with
                    int had_received = (g_received_buffer.count > 0);
                    
                    // Merge ALL operations (local + received) starting from baseline
                    // This allows received operations to override local ones via LWW
                    printf("Merging from baseline, local=%d, received=%d\n", 
                           g_local_buffer.count, g_received_buffer.count);
                    memcpy(&g_current_doc, &g_baseline_doc, sizeof(Document));
                    merge_updates(&g_local_buffer, &g_received_buffer, &g_current_doc);
                    
                    // Save the merged result
                    save_document(&g_current_doc, g_doc_filename);
                    
                    // Update tracking
                    memcpy(&g_old_doc, &g_current_doc, sizeof(Document));
                    // Only update baseline if we merged with received operations
                    // Otherwise keep old baseline for future conflict resolution
                    if (had_received) {
                        printf("Updating baseline (had received ops)\n");
                        memcpy(&g_baseline_doc, &g_current_doc, sizeof(Document));
                    } else {
                        printf("Keeping old baseline (no received ops yet)\n");
                    }
                    g_last_mtime = get_file_mtime(g_doc_filename);
                    
                    display_document(&g_current_doc, g_doc_filename);
                } else {
                    // Buffer not full yet, update current doc and display
                    memcpy(&g_current_doc, &new_doc, sizeof(Document));
                    display_document(&g_current_doc, g_doc_filename);
                }
                
                g_last_mtime = current_mtime;
            }
        }
    }
    
    // Wait for listener thread to finish
    pthread_join(listener_tid, NULL);
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <user_id>\n", argv[0]);
        fprintf(stderr, "Example: %s user_1\n", argv[0]);
        return 1;
    }

    // Set up signal handler
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // Initialize user ID
    strncpy(g_user_id, argv[1], MAX_USER_ID_LEN - 1);
    g_user_id[MAX_USER_ID_LEN - 1] = '\0';

    // Set document filename
    snprintf(g_doc_filename, sizeof(g_doc_filename), "%s_doc.txt", g_user_id);

    // Set queue name
    snprintf(g_queue_name, sizeof(g_queue_name), "/queue_%s", g_user_id);

    printf("Starting SyncText Editor for %s\n", g_user_id);
    printf("========================================\n\n");

    // Initialize shared memory
    if (init_shared_memory() != 0) {
        fprintf(stderr, "Failed to initialize shared memory\n");
        return 1;
    }

    // Register user
    if (register_user(g_user_id) != 0) {
        fprintf(stderr, "Failed to register user\n");
        cleanup_shared_memory();
        return 1;
    }

    // Initialize message queue
    if (init_message_queue(g_queue_name) != 0) {
        fprintf(stderr, "Failed to initialize message queue\n");
        unregister_user(g_user_id);
        cleanup_shared_memory();
        return 1;
    }

    // Check if document exists, if not create it
    if (access(g_doc_filename, F_OK) != 0) {
        printf("Creating initial document: %s\n", g_doc_filename);
        init_document(&g_current_doc, g_doc_filename);
    }

    // Display active users
    char active_users[256];
    get_active_users(active_users, sizeof(active_users));
    printf("Active users: %s\n\n", active_users);

    printf("You can now edit %s in any text editor.\n", g_doc_filename);
    printf("Changes will be detected and synchronized automatically.\n");
    printf("Press Ctrl+C to exit.\n\n");

    sleep(2);

    // Start monitoring and synchronization
    monitor_and_sync();

    // Cleanup
    printf("\nShutting down...\n");
    unregister_user(g_user_id);
    cleanup_message_queue();
    cleanup_shared_memory();

    printf("Goodbye!\n");
    return 0;
}
