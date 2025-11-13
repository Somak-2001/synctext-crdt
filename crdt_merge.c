#include "common.h"

// Check if two updates conflict
int detect_conflict(UpdateObject *op1, UpdateObject *op2) {
    // Same line?
    if (op1->line_number != op2->line_number) {
        return 0;
    }

    // Overlapping column ranges?
    int op1_start = op1->col_start;
    int op1_end = op1->col_end;
    int op2_start = op2->col_start;
    int op2_end = op2->col_end;

    // Check for overlap or same insertion point
    // col_end is exclusive (one past the last character)
    // Two operations conflict if:
    // 1. They modify overlapping ranges, OR
    // 2. They insert/modify at the same position
    
    // If both operations affect the same position (even if just inserting)
    if (op1_start == op2_start && op1_end == op2_end) {
        return 1; // Same position - conflict
    }
    
    // Check for overlapping ranges
    // Ranges are separate only if one ends before the other starts
    if (op1_end < op2_start || op2_end < op1_start) {
        return 0; // No overlap
    }

    return 1; // Conflict detected
}

// Resolve conflict using Last-Writer-Wins (LWW)
UpdateObject* resolve_conflict(UpdateObject *op1, UpdateObject *op2) {
    // Compare timestamps
    if (op1->timestamp > op2->timestamp) {
        return op1;
    } else if (op2->timestamp > op1->timestamp) {
        return op2;
    } else {
        // Timestamps equal, use smaller user_id
        if (strcmp(op1->user_id, op2->user_id) < 0) {
            return op1;
        } else {
            return op2;
        }
    }
}

// Sort updates by line number and column start
void sort_updates(UpdateObject *updates, int count) {
    for (int i = 0; i < count - 1; i++) {
        for (int j = 0; j < count - i - 1; j++) {
            int swap = 0;
            
            if (updates[j].line_number > updates[j + 1].line_number) {
                swap = 1;
            } else if (updates[j].line_number == updates[j + 1].line_number &&
                       updates[j].col_start > updates[j + 1].col_start) {
                swap = 1;
            }
            
            if (swap) {
                UpdateObject temp = updates[j];
                updates[j] = updates[j + 1];
                updates[j + 1] = temp;
            }
        }
    }
}

// Apply a single update to the document
void apply_update(Document *doc, UpdateObject *update) {
    int line = update->line_number;
    
    // Ensure line exists
    if (line >= doc->line_count) {
        // Add empty lines if needed
        while (doc->line_count <= line && doc->line_count < MAX_LINES) {
            doc->lines[doc->line_count][0] = '\0';
            doc->line_count++;
        }
    }
    
    if (line >= MAX_LINES) {
        return; // Can't add more lines
    }

    char *current_line = doc->lines[line];
    int current_len = strlen(current_line);
    
    // Ensure column positions are valid
    int col_start = (update->col_start < current_len) ? update->col_start : current_len;
    int col_end = (update->col_end < current_len) ? update->col_end : current_len;
    
    char new_line[MAX_LINE_LEN];
    
    // Build new line
    // Part 1: Before change
    strncpy(new_line, current_line, col_start);
    new_line[col_start] = '\0';
    
    // Part 2: New content
    strncat(new_line, update->new_content, MAX_LINE_LEN - strlen(new_line) - 1);
    
    // Part 3: After change
    if (col_end < current_len) {
        strncat(new_line, current_line + col_end, MAX_LINE_LEN - strlen(new_line) - 1);
    }
    
    // Update the line
    strncpy(doc->lines[line], new_line, MAX_LINE_LEN - 1);
    doc->lines[line][MAX_LINE_LEN - 1] = '\0';
}

// Merge local and received updates using CRDT
void merge_updates(OperationBuffer *local_buf, OperationBuffer *received_buf, Document *doc) {
    if (local_buf->count == 0 && received_buf->count == 0) {
        return;
    }

    printf("\n[Merging updates: %d local, %d received]\n", 
           local_buf->count, received_buf->count);

    // Combine all updates into a single array
    UpdateObject all_updates[MAX_OPERATIONS * 2];
    int total_count = 0;
    
    for (int i = 0; i < local_buf->count; i++) {
        all_updates[total_count++] = local_buf->operations[i];
    }
    
    for (int i = 0; i < received_buf->count; i++) {
        all_updates[total_count++] = received_buf->operations[i];
    }

    // Mark which updates should be applied (not discarded due to conflicts)
    int should_apply[MAX_OPERATIONS * 2];
    for (int i = 0; i < total_count; i++) {
        should_apply[i] = 1; // Assume all should be applied initially
    }
    
    // Detect and resolve conflicts
    // For each pair of updates, check if they conflict
    for (int i = 0; i < total_count; i++) {
        if (!should_apply[i]) continue; // Already discarded
        
        for (int j = i + 1; j < total_count; j++) {
            if (!should_apply[j]) continue; // Already discarded
            
            // Check if these two updates conflict
            if (detect_conflict(&all_updates[i], &all_updates[j])) {
                printf("  Conflict detected: Line %d between %s (ts:%ld) and %s (ts:%ld)\n",
                       all_updates[i].line_number, 
                       all_updates[i].user_id, all_updates[i].timestamp,
                       all_updates[j].user_id, all_updates[j].timestamp);
                
                // Resolve using LWW
                UpdateObject *winner = resolve_conflict(&all_updates[i], &all_updates[j]);
                
                // Discard the loser
                if (winner == &all_updates[i]) {
                    should_apply[j] = 0;
                    printf("  Resolved: %s wins (timestamp: %ld > %ld)\n", 
                           all_updates[i].user_id, all_updates[i].timestamp, all_updates[j].timestamp);
                } else {
                    should_apply[i] = 0;
                    printf("  Resolved: %s wins (timestamp: %ld > %ld)\n", 
                           all_updates[j].user_id, all_updates[j].timestamp, all_updates[i].timestamp);
                    break; // Move to next i since this one is discarded
                }
            }
        }
    }
    
    // Sort remaining updates by line number and column position
    // This ensures we apply them in a consistent order
    UpdateObject to_apply[MAX_OPERATIONS * 2];
    int apply_count = 0;
    
    for (int i = 0; i < total_count; i++) {
        if (should_apply[i]) {
            to_apply[apply_count++] = all_updates[i];
        }
    }
    
    // Sort the updates to apply
    sort_updates(to_apply, apply_count);
    
    // Apply all winning/non-conflicting updates
    for (int i = 0; i < apply_count; i++) {
        apply_update(doc, &to_apply[i]);
        
        const char *op_name = (to_apply[i].op_type == OP_INSERT) ? "INSERT" :
                              (to_apply[i].op_type == OP_DELETE) ? "DELETE" : "REPLACE";
        printf("  Applied %s: Line %d, col %d-%d by %s\n",
               op_name, to_apply[i].line_number, to_apply[i].col_start, 
               to_apply[i].col_end, to_apply[i].user_id);
    }

    // Clear buffers after successful merge
    local_buf->count = 0;
    received_buf->count = 0;
    
    printf("[Merge complete]\n\n");
}
