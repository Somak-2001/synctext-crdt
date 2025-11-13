#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <pthread.h>
#include <mqueue.h>
#include <errno.h>
#include <signal.h>

#define MAX_USERS 5
#define MAX_USER_ID_LEN 32
#define MAX_LINE_LEN 1024
#define MAX_LINES 100
#define MAX_QUEUE_NAME 64
#define MAX_OPERATIONS 5
#define MONITOR_INTERVAL 2
#define SHM_NAME "/synctext_registry"
#define MAX_CONTENT_LEN 512

// Operation types
typedef enum {
    OP_INSERT,
    OP_DELETE,
    OP_REPLACE
} OperationType;

// Update object structure
typedef struct {
    OperationType op_type;
    int line_number;
    int col_start;
    int col_end;
    char old_content[MAX_CONTENT_LEN];
    char new_content[MAX_CONTENT_LEN];
    long timestamp;
    char user_id[MAX_USER_ID_LEN];
} UpdateObject;

// User registry entry
typedef struct {
    char user_id[MAX_USER_ID_LEN];
    char queue_name[MAX_QUEUE_NAME];
    int active;
} UserEntry;

// Shared memory registry
typedef struct {
    UserEntry users[MAX_USERS];
    int user_count;
} UserRegistry;

// Document structure
typedef struct {
    char lines[MAX_LINES][MAX_LINE_LEN];
    int line_count;
    time_t last_modified;
} Document;

// Operation buffer
typedef struct {
    UpdateObject operations[MAX_OPERATIONS];
    int count;
    pthread_mutex_t mutex;
} OperationBuffer;

// Global variables
extern char g_user_id[MAX_USER_ID_LEN];
extern char g_doc_filename[256];
extern char g_queue_name[MAX_QUEUE_NAME];
extern mqd_t g_mq;
extern UserRegistry *g_registry;
extern int g_shm_fd;
extern Document g_current_doc;
extern OperationBuffer g_local_buffer;
extern OperationBuffer g_received_buffer;
extern volatile sig_atomic_t g_running;

// Function declarations from user_management.c
int init_shared_memory();
int register_user(const char *user_id);
void unregister_user(const char *user_id);
void get_active_users(char *output, size_t max_len);
int get_user_count();
void cleanup_shared_memory();

// Function declarations from file_monitor.c
void init_document(Document *doc, const char *filename);
int load_document(Document *doc, const char *filename);
int save_document(Document *doc, const char *filename);
void detect_changes(Document *old_doc, Document *new_doc, OperationBuffer *buffer);
void display_document(Document *doc, const char *filename);
long get_file_mtime(const char *filename);
void compare_lines(const char *old_line, const char *new_line, int line_num, 
                   OperationBuffer *buffer, const char *user_id);

// Function declarations from message_queue.c
int init_message_queue(const char *queue_name);
void cleanup_message_queue();
int send_update(const char *target_queue, UpdateObject *update);
int receive_update(UpdateObject *update);
void broadcast_updates(OperationBuffer *buffer);

// Function declarations from crdt_merge.c
void merge_updates(OperationBuffer *local_buf, OperationBuffer *received_buf, Document *doc);
int detect_conflict(UpdateObject *op1, UpdateObject *op2);
UpdateObject* resolve_conflict(UpdateObject *op1, UpdateObject *op2);
void apply_update(Document *doc, UpdateObject *update);
void sort_updates(UpdateObject *updates, int count);

// Utility functions
long get_timestamp();
void clear_screen();
void print_update(UpdateObject *update);

#endif // COMMON_H
