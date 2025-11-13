#!/bin/bash

echo "=========================================="
echo "Conflict Resolution Test - SyncText"
echo "=========================================="
echo ""

# Function to update a specific line in a file
update_line() {
    local file=$1
    local line_num=$2
    local new_content=$3
    
    awk -v line="$line_num" -v content="$new_content" \
        'NR==line {print content; next} {print}' "$file" > "$file.tmp"
    mv "$file.tmp" "$file"
}

# Clean up
make cleanall > /dev/null 2>&1
make > /dev/null 2>&1

# Start users
echo "Starting users..."
./editor user_1 > /tmp/user1.log 2>&1 &
USER1_PID=$!
sleep 3

./editor user_2 > /tmp/user2.log 2>&1 &
USER2_PID=$!
sleep 3

echo "✅ Users started"
echo ""

echo "Initial documents:"
cat user_1_doc.txt
echo ""

echo "=========================================="
echo "TEST: Conflicting Edits (LWW Resolution)"
echo "=========================================="
echo ""

# User 1 edits line 3 first
echo "User 1 editing line 3 at timestamp T..."
update_line "user_1_doc.txt" 3 "Welcome to SyncText v1.0"
sleep 3

# User 2 edits the same line later (should win)
echo "User 2 editing line 3 at timestamp T+2 (later)..."
sleep 2
update_line "user_2_doc.txt" 3 "Welcome to SyncText v2.0"
sleep 8

echo ""
echo "After conflicting edits:"
echo ""
echo "User 1 document:"
cat user_1_doc.txt
echo ""
echo "User 2 document:"
cat user_2_doc.txt
echo ""

# Check convergence
LINE3_U1=$(sed -n '3p' user_1_doc.txt)
LINE3_U2=$(sed -n '3p' user_2_doc.txt)

echo "Verification:"
echo "  User 1 Line 3: $LINE3_U1"
echo "  User 2 Line 3: $LINE3_U2"
echo ""

if [ "$LINE3_U1" == "$LINE3_U2" ]; then
    echo "✅ PASS: Users converged to same state"
    
    if [[ "$LINE3_U1" == *"v2.0"* ]]; then
        echo "✅ PASS: Later timestamp (user_2) won the conflict (LWW working correctly)"
    elif [[ "$LINE3_U1" == *"v1.0"* ]]; then
        echo "⚠️  WARNING: Earlier timestamp won (unexpected)"
    else
        echo "⚠️  WARNING: Unexpected result: $LINE3_U1"
    fi
else
    echo "❌ FAIL: Users did not converge"
    echo "  This may indicate CRDT conflict resolution needs more time"
fi

echo ""
echo "=========================================="
echo "Checking logs for conflict detection..."
echo "=========================================="

if grep -q "Conflict detected" /tmp/user1.log || grep -q "Conflict detected" /tmp/user2.log; then
    echo "✅ Conflict detection working"
    echo ""
    echo "Conflict resolution details:"
    grep -A 2 "Conflict detected" /tmp/user1.log /tmp/user2.log | head -10
else
    echo "ℹ️  No conflicts detected in logs (may not have overlapped)"
fi

echo ""
echo "Cleaning up..."
kill $USER1_PID $USER2_PID 2>/dev/null
sleep 2

echo "=========================================="
echo "Test Complete!"
echo "=========================================="
