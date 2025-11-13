# DESIGNDOC - SyncText CRDT-Based Collaborative Text Editor

## System Architecture

### High-Level Design Overview

SyncText is a distributed collaborative text editor that enables multiple users to edit the same document simultaneously without locks. The system uses CRDT (Conflict-Free Replicated Data Types) principles to ensure eventual consistency across all replicas.

```
┌─────────────────────────────────────────────────────────────┐
│                    User Terminal (Process)                   │
├─────────────────────────────────────────────────────────────┤
│  ┌─────────────────┐         ┌──────────────────┐          │
│  │   Main Thread   │         │ Listener Thread  │          │
│  │                 │         │                  │          │
│  │ - File Monitor  │         │ - Receive Updates│          │
│  │ - Change Detect │         │ - Buffer Updates │          │
│  │ - Broadcast     │         │ - Trigger Merge  │          │
│  └────────┬────────┘         └────────┬─────────┘          │
│           │                           │                     │
│           └───────────┬───────────────┘                     │
│                       │                                     │
│              ┌────────▼─────────┐                          │
│              │  CRDT Merge      │                          │
│              │  Engine          │                          │
│              └────────┬─────────┘                          │
│                       │                                     │
│              ┌────────▼─────────┐                          │
│              │ Local Document   │                          │
│              │  (user_X_doc.txt)│                          │
│              └──────────────────┘                          │
└─────────────────────────────────────────────────────────────┘
                       │
                       │ Message Queues
                       ▼
┌─────────────────────────────────────────────────────────────┐
│              Shared Memory (User Registry)                   │
│  ┌──────────┬──────────┬──────────┬──────────┬──────────┐  │
│  │ User 1   │ User 2   │ User 3   │ User 4   │ User 5   │  │
│  │ Queue    │ Queue    │ Queue    │ Queue    │ Queue    │  │
│  └──────────┴──────────┴──────────┴──────────┴──────────┘  │
└─────────────────────────────────────────────────────────────┘
```

### Major Components

1. **User Management Module** (`user_management.c`)
   - Manages shared memory registry
   - Handles user registration/unregistration
   - Provides user discovery functionality

2. **File Monitor Module** (`file_monitor.c`)
   - Monitors local document for changes
   - Detects modifications using file metadata
   - Performs line-by-line diff to identify changes
   - Creates update objects for detected changes

3. **Message Queue Module** (`message_queue.c`)
   - Manages POSIX message queues
   - Handles broadcasting to other users
   - Receives updates from other users

4. **CRDT Merge Module** (`crdt_merge.c`)
   - Implements conflict detection algorithm
   - Resolves conflicts using Last-Writer-Wins (LWW)
   - Applies updates to local document
   - Ensures convergence across all replicas

5. **Main Editor** (`editor.c`)
   - Coordinates all modules
   - Implements multi-threading
   - Manages main monitoring loop

### Key Data Structures

#### UpdateObject
```c
typedef struct {
    OperationType op_type;      // INSERT, DELETE, or REPLACE
    int line_number;             // Line being modified
    int col_start;               // Starting column (inclusive)
    int col_end;                 // Ending column (exclusive - one past last char)
    char old_content[512];       // Content before change
    char new_content[512];       // Content after change
    long timestamp;              // Millisecond timestamp
    char user_id[32];            // User who made the change
} UpdateObject;
```

**Note**: `col_end` is exclusive (points one past the last character), following standard range conventions.

#### UserRegistry (Shared Memory)
```c
typedef struct {
    UserEntry users[MAX_USERS];  // Array of user entries
    int user_count;              // Atomic counter
} UserRegistry;
```

#### Document
```c
typedef struct {
    char lines[MAX_LINES][MAX_LINE_LEN];  // Document lines
    int line_count;                        // Number of lines
    time_t last_modified;                  // Last modification time
} Document;
```

#### OperationBuffer
```c
typedef struct {
    UpdateObject operations[MAX_OPERATIONS];  // Buffer of operations
    int count;                                 // Current count
    pthread_mutex_t mutex;                     // Mutex (not used in lock-free mode)
} OperationBuffer;
```

## Implementation Details

### Part 1: Change Detection (File Monitoring Approach)

#### File Monitoring Strategy
1. **Periodic Polling**: Check file modification time every 2 seconds using `stat()` system call
2. **Modification Detection**: Compare current `st_mtime` with previously stored value
3. **Content Loading**: When modification detected, read entire file into memory
4. **Line-by-Line Comparison**: Compare old and new versions line by line

#### Change Identification Algorithm
```
For each line in document:
    If old_line != new_line:
        1. Find first differing character (col_start)
        2. Find last differing character (col_end)
        3. Extract old_content = old_line[col_start:col_end]
        4. Extract new_content = new_line[col_start:col_end]
        5. Determine operation type:
           - INSERT if old_content is empty
           - DELETE if new_content is empty
           - REPLACE otherwise
        6. Create UpdateObject with timestamp and user_id
        7. Add to local operation buffer
```

#### Display Updates
- Clear screen and redisplay entire document after changes
- Show line numbers and content
- Display active users list
- Show detected changes with details

### Part 2: Message Queues and Shared Memory

#### Shared Memory Structure
- **Name**: `/synctext_registry`
- **Size**: `sizeof(UserRegistry)`
- **Access**: All users map the same shared memory segment
- **Synchronization**: Atomic operations for user_count (`__sync_fetch_and_add`)

#### Message Queue Architecture
- **Per-User Queue**: Each user has their own queue `/queue_<user_id>`
- **Non-blocking**: Queues opened with `O_NONBLOCK` flag
- **Message Size**: `sizeof(UpdateObject)`
- **Max Messages**: 10 per queue

#### Broadcasting Mechanism
```
When local_buffer reaches 5 operations:
    For each active user in registry:
        If user != self:
            For each operation in buffer:
                Send operation to user's message queue
    Clear local buffer
```

#### Multi-Threading Architecture

**Main Thread Responsibilities:**
- Monitor file for changes (every 2 seconds)
- Detect and identify changes
- Accumulate operations in local buffer
- Broadcast when buffer reaches 5 operations
- Periodic merge of pending operations
- Display document updates

**Listener Thread Responsibilities:**
- Continuously poll own message queue (every 100ms)
- Receive UpdateObjects from other users
- Add received updates to received buffer
- Trigger merge when received buffer reaches 5 operations
- Run concurrently without blocking main thread

**Thread Communication:**
- Shared global buffers: `g_local_buffer`, `g_received_buffer`
- Shared document: `g_current_doc`
- No locks used - relies on operation atomicity and CRDT properties

### Part 3: CRDT Merge Algorithm

#### Conflict Detection
```c
bool detect_conflict(UpdateObject *op1, UpdateObject *op2) {
    // Same line?
    if (op1->line_number != op2->line_number)
        return false;
    
    // Check for same position (even if both inserting at same spot)
    if (op1->col_start == op2->col_start && op1->col_end == op2->col_end)
        return true;  // Same position - conflict
    
    // Overlapping columns?
    // col_end is exclusive (one past last character)
    if (op1->col_end < op2->col_start || op2->col_end < op1->col_start)
        return false;  // No overlap
    
    return true;  // Conflict exists
}
```

**Key Fix**: Added explicit check for same-position operations. When two operations affect the exact same position (e.g., both inserting at col 0-0), they must be detected as conflicting even though the range check might fail.

#### Last-Writer-Wins (LWW) Resolution
```c
UpdateObject* resolve_conflict(UpdateObject *op1, UpdateObject *op2) {
    // Primary: Compare timestamps
    if (op1->timestamp > op2->timestamp)
        return op1;
    if (op2->timestamp > op1->timestamp)
        return op2;
    
    // Tiebreaker: Smaller user_id wins
    if (strcmp(op1->user_id, op2->user_id) < 0)
        return op1;
    else
        return op2;
}
```

#### Merge Process with Baseline Tracking
```
1. Save baseline before first local operation in batch
   - Baseline = document state before any local edits
   
2. When buffer reaches 5 operations:
   a. Broadcast operations to other users
   b. Start merge from baseline document
   c. Combine all updates (local + received) into single array
   d. For each pair of updates:
      - Check for conflicts
      - If conflict: apply LWW resolution, mark loser as skipped
   e. Sort remaining updates by line and column
   f. Apply all winning/non-conflicting updates to baseline
   g. Save result to file
   h. Update baseline ONLY if received operations were merged
      - If only local ops: keep old baseline for future conflicts
      - If received ops present: update baseline to merged result
   
3. Clear both buffers
4. Update display
```

**Critical Design**: Baseline tracking ensures proper conflict resolution across multiple merge cycles. Local operations can be overridden by later received operations with higher timestamps.

#### Update Application
```
To apply update to line:
    1. Split line into three parts:
       - Before change: line[0:col_start]
       - Change region: new_content
       - After change: line[col_end:end]
    2. Concatenate parts to form new line
    3. Replace old line with new line
```

## Design Decisions

### Lock-Free Operation

**Decision**: Use atomic operations and CRDT properties instead of locks

**Rationale**:
- CRDT properties (commutativity, associativity, idempotency) ensure correctness
- Atomic operations for shared counters (`__sync_fetch_and_add`)
- Message queues provide natural serialization
- Each user has independent buffers
- Conflicts resolved deterministically using timestamps

**Implementation**:
- No `pthread_mutex_lock()` calls in critical paths
- User count updated atomically
- Message queues handle concurrent access
- Buffers accessed by single thread or during merge

### Timestamp Precision

**Decision**: Use millisecond timestamps

**Rationale**:
- Second-level precision insufficient for concurrent edits
- Milliseconds provide good balance between precision and overhead
- Uses `clock_gettime(CLOCK_REALTIME)` for accuracy

### Operation Buffering

**Decision**: Accumulate 5 operations before broadcasting

**Rationale**:
- Reduces message queue overhead
- Batches related changes together
- Balances latency vs. efficiency
- Prevents queue overflow with rapid edits

### File Monitoring Interval

**Decision**: Check file every 2 seconds

**Rationale**:
- Balance between responsiveness and CPU usage
- Users typically save after completing a thought
- Reduces unnecessary file system calls
- Can be adjusted based on requirements

### Shared Memory vs. Distributed

**Decision**: Use shared memory for user registry

**Rationale**:
- All users on same machine (project requirement)
- Faster than network communication
- Simpler implementation
- Atomic operations available

**Trade-off**: Cannot extend to distributed systems without modification

### Baseline Tracking for Multi-Cycle Merges

#### Problem
When users make multiple batches of edits, each user's document state diverges. Without proper baseline tracking:
- User1 makes "Somak 1", merges locally
- User2 makes "Somak 2" (later timestamp), broadcasts
- User1 receives User2's ops, but baseline already has "Somak 1"
- Conflict resolution fails because baseline is stale

#### Solution: Conditional Baseline Updates
```c
// Global state
Document g_baseline_doc;  // Baseline before local operations
Document g_old_doc;       // For change detection
Document g_current_doc;   // Current working state

// Before first local operation in batch
if (g_local_buffer.count == 0) {
    memcpy(&g_baseline_doc, &g_old_doc, sizeof(Document));
}

// After merge
int had_received = (g_received_buffer.count > 0);
if (had_received) {
    // Update baseline only when merging with received ops
    memcpy(&g_baseline_doc, &g_current_doc, sizeof(Document));
} else {
    // Keep old baseline for future conflict resolution
    // Local changes are temporary until synchronized
}
```

#### Example Scenario
```
Initial: Line 4 is empty

Batch 1:
- User1: "Somak 1" (T1) → baseline stays empty
- User2: "Somak 2" (T2) → broadcasts
- User1 receives → merges from empty baseline
- Conflict: T2 > T1 → User2 wins → "Somak 2"
- Baseline updated to "Somak 2" (had received ops)

Batch 2:
- User1: "Somak 12" (T3) → baseline stays "Somak 2"
- User2: "Somak 22" (T4) → broadcasts
- User1 receives → merges from baseline "Somak 2"
- Conflict: T4 > T3 → User2 wins → "Somak 22"
- Baseline updated to "Somak 22"

Result: Both users converge to "Somak 22" ✓
```

## Challenges and Solutions

### Challenge 1: Race Conditions in User Registration

**Problem**: Multiple users registering simultaneously could corrupt registry

**Solution**:
- Use atomic increment for user_count
- Each user finds empty slot independently
- Active flag set atomically
- Shared memory provides visibility

### Challenge 2: Message Queue Overflow

**Problem**: Rapid edits could overflow message queues

**Solution**:
- Buffer operations (max 5) before broadcasting
- Non-blocking queues prevent deadlock
- Periodic merge clears buffers
- Queue size (10 messages) sufficient for typical use

### Challenge 3: Detecting Exact Change Location

**Problem**: Need precise column ranges for conflict detection

**Solution**:
- Compare strings character by character
- Find first and last difference
- Extract exact changed substring
- Store both old and new content for verification

### Challenge 4: Concurrent File Access

**Problem**: User editing file while program reads it

**Solution**:
- Use file modification time to detect saves
- Only read file after user saves (stable state)
- Keep previous version in memory for comparison
- No locks needed - file system handles concurrent reads

### Challenge 5: Thread Synchronization Without Locks

**Problem**: Main thread and listener thread accessing shared buffers

**Solution**:
- Separate buffers for local and received operations
- Main thread owns local_buffer
- Listener thread owns received_buffer
- Merge operation is only point of interaction
- Document updates atomic at line level

### Challenge 6: Ensuring Convergence

**Problem**: All users must reach same final state

**Solution**:
- Deterministic conflict resolution (LWW)
- Same timestamp comparison logic everywhere
- Consistent user_id tiebreaker
- All users apply same CRDT rules
- Operations commutative and idempotent

### Challenge 7: Handling Dynamic Users

**Problem**: Users joining/leaving during operation

**Solution**:
- Registry updated atomically
- Broadcast checks current active users
- Failed sends to inactive users ignored
- New users see current registry state
- No coordination needed for join/leave

### Challenge 8: Same-Position Conflict Detection

**Problem**: When two users insert at the same empty position (e.g., both at col 0-0), the original overlap check failed:
```c
// Buggy code
if (op1->col_end <= op2->col_start || op2->col_end <= op1->col_start)
    return false;  // No overlap
// With both at 0-0: 0 <= 0 is TRUE → incorrectly returns "no conflict"
```

**Solution**: Add explicit check for same-position operations:
```c
// Fixed code
if (op1->col_start == op2->col_start && op1->col_end == op2->col_end)
    return true;  // Same position - always conflict

if (op1->col_end < op2->col_start || op2->col_end < op1->col_start)
    return false;  // No overlap (strict inequality)
```

**Impact**: Prevents "Somak 1Somak 2" duplication when both users edit same location

### Challenge 9: Baseline Staleness Across Multiple Merges

**Problem**: Updating baseline after every local merge caused it to include unsynced local changes, breaking conflict resolution in subsequent batches.

**Solution**: Conditional baseline updates:
- Update baseline ONLY when merging with received operations
- Keep old baseline when doing local-only merge
- This preserves the "last synchronized state" for proper conflict resolution

**Impact**: Ensures local operations can be properly overridden by later received operations with higher timestamps

## Debugging Approach

### Logging Strategy
- Print all detected changes with details
- Show broadcast operations
- Display merge decisions
- Log conflict resolution
- Track buffer states

### Testing Methodology
1. Single user testing (change detection)
2. Two user testing (basic synchronization)
3. Conflict testing (same line edits)
4. Stress testing (rapid edits)
5. Dynamic user testing (join/leave)

### Common Issues Debugged
- Timestamp comparison edge cases
- Column range calculation errors
- Buffer overflow handling
- Message queue cleanup
- Shared memory initialization

## Performance Considerations

### Time Complexity
- Change detection: O(n) where n = number of lines
- Conflict detection: O(m²) where m = number of operations (max 10)
- Merge operation: O(m²) worst case
- Overall: Acceptable for small documents and operation batches

### Space Complexity
- Document: O(lines × line_length)
- Buffers: O(max_operations × update_size) = O(5 × 1KB) ≈ 5KB
- Shared memory: O(max_users) = O(5) ≈ 1KB
- Total: Minimal memory footprint

### Scalability Limits
- Maximum 5 users (shared memory array size)
- Maximum 100 lines per document
- Maximum 1024 characters per line
- Maximum 5 operations per buffer

### Optimization Opportunities
- Incremental diff instead of full document comparison
- Compressed update objects
- Adaptive monitoring interval
- Line-level locking for large documents (if locks allowed)

## CRDT Properties Verification

### Commutativity
Operations can be applied in any order because:
- Conflicts resolved deterministically by timestamp
- Non-conflicting operations independent
- Same final state regardless of application order

### Associativity
Grouping doesn't matter because:
- Each operation applied individually
- Conflict resolution pairwise
- Final state independent of grouping

### Idempotency
Applying same operation multiple times safe because:
- Timestamp prevents re-application
- Duplicate detection possible
- Same result if operation repeated

## Conclusion

The implementation successfully achieves a lock-free collaborative text editor using CRDT principles. The system demonstrates:

- **Correctness**: All users converge to same state through proper conflict resolution
- **Lock-Freedom**: No mutexes in critical paths, relies on CRDT properties
- **Scalability**: Supports up to 5 concurrent users efficiently
- **Responsiveness**: Changes detected within 2 seconds
- **Robustness**: Handles conflicts deterministically using LWW with millisecond timestamps
- **Proper Synchronization**: Baseline tracking ensures correct conflict resolution across multiple merge cycles

### Key Improvements Implemented

1. **Enhanced Conflict Detection**: Fixed same-position operation detection to prevent content duplication
2. **Baseline Tracking**: Conditional baseline updates preserve synchronization state for proper LWW resolution
3. **Multi-Cycle Correctness**: Local operations can be overridden by later received operations across multiple batches

The design balances simplicity with functionality, providing a solid foundation for understanding distributed systems and CRDT-based synchronization. The implementation correctly handles edge cases like same-position insertions and multi-batch conflict resolution, ensuring true eventual consistency.
