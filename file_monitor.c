#include "common.h"

// Initialize document with default content
void init_document(Document *doc, const char *filename) {
    doc->line_count = 4;
    strcpy(doc->lines[0], "Hello World");
    strcpy(doc->lines[1], "This is a collaborative editor");
    strcpy(doc->lines[2], "Welcome to SyncText");
    strcpy(doc->lines[3], "Edit this document and see real-time updates");
    doc->last_modified = 0;
    
    // Save initial document
    save_document(doc, filename);
}

// Load document from file
int load_document(Document *doc, const char *filename) {
    FILE *fp = fopen(filename, "r");
    if (fp == NULL) {
        return -1;
    }

    doc->line_count = 0;
    while (fgets(doc->lines[doc->line_count], MAX_LINE_LEN, fp) != NULL && 
           doc->line_count < MAX_LINES) {
        // Remove trailing newline
        size_t len = strlen(doc->lines[doc->line_count]);
        if (len > 0 && doc->lines[doc->line_count][len - 1] == '\n') {
            doc->lines[doc->line_count][len - 1] = '\0';
        }
        doc->line_count++;
    }

    fclose(fp);
    doc->last_modified = get_file_mtime(filename);
    return 0;
}

// Save document to file
int save_document(Document *doc, const char *filename) {
    FILE *fp = fopen(filename, "w");
    if (fp == NULL) {
        perror("fopen");
        return -1;
    }

    for (int i = 0; i < doc->line_count; i++) {
        fprintf(fp, "%s\n", doc->lines[i]);
    }

    fclose(fp);
    return 0;
}

// Get file modification time
long get_file_mtime(const char *filename) {
    struct stat st;
    if (stat(filename, &st) == -1) {
        return 0;
    }
    return st.st_mtime;
}

// Compare two lines and detect changes
void compare_lines(const char *old_line, const char *new_line, int line_num, 
                   OperationBuffer *buffer, const char *user_id) {
    if (buffer->count >= MAX_OPERATIONS) {
        return;
    }

    UpdateObject *update = &buffer->operations[buffer->count];
    update->line_number = line_num;
    update->timestamp = get_timestamp();
    strncpy(update->user_id, user_id, MAX_USER_ID_LEN - 1);

    int old_len = strlen(old_line);
    int new_len = strlen(new_line);

    // Find first difference
    int start = 0;
    while (start < old_len && start < new_len && old_line[start] == new_line[start]) {
        start++;
    }

    // Find last difference
    int old_end = old_len - 1;
    int new_end = new_len - 1;
    while (old_end >= start && new_end >= start && old_line[old_end] == new_line[new_end]) {
        old_end--;
        new_end--;
    }

    update->col_start = start;
    update->col_end = old_end + 1;

    // Extract old and new content
    int old_change_len = old_end - start + 1;
    int new_change_len = new_end - start + 1;

    if (old_change_len > 0) {
        strncpy(update->old_content, old_line + start, old_change_len);
        update->old_content[old_change_len] = '\0';
    } else {
        update->old_content[0] = '\0';
    }

    if (new_change_len > 0) {
        strncpy(update->new_content, new_line + start, new_change_len);
        update->new_content[new_change_len] = '\0';
    } else {
        update->new_content[0] = '\0';
    }

    // Determine operation type
    if (old_change_len == 0 && new_change_len > 0) {
        update->op_type = OP_INSERT;
    } else if (old_change_len > 0 && new_change_len == 0) {
        update->op_type = OP_DELETE;
    } else {
        update->op_type = OP_REPLACE;
    }

    buffer->count++;
}

// Detect changes between old and new document
void detect_changes(Document *old_doc, Document *new_doc, OperationBuffer *buffer) {
    int max_lines = (old_doc->line_count > new_doc->line_count) ? 
                     old_doc->line_count : new_doc->line_count;

    for (int i = 0; i < max_lines && buffer->count < MAX_OPERATIONS; i++) {
        const char *old_line = (i < old_doc->line_count) ? old_doc->lines[i] : "";
        const char *new_line = (i < new_doc->line_count) ? new_doc->lines[i] : "";

        if (strcmp(old_line, new_line) != 0) {
            compare_lines(old_line, new_line, i, buffer, g_user_id);
        }
    }
}

// Display document in terminal
void display_document(Document *doc, const char *filename) {
    clear_screen();
    
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char time_str[32];
    strftime(time_str, sizeof(time_str), "%H:%M:%S", tm_info);

    printf("\n");
    printf("========================================\n");
    printf("Document: %s\n", filename);
    printf("Last updated: %s\n", time_str);
    printf("----------------------------------------\n");
    
    for (int i = 0; i < doc->line_count; i++) {
        printf("Line %d: %s\n", i, doc->lines[i]);
    }
    
    printf("----------------------------------------\n");
    
    char active_users[256];
    get_active_users(active_users, sizeof(active_users));
    printf("Active users: %s\n", active_users);
    printf("Monitoring for changes...\n");
    printf("========================================\n");
}
