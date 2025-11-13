#!/bin/bash

echo "=========================================="
echo "Testing SyncText - CRDT Collaborative Editor"
echo "=========================================="
echo ""

# Clean up
echo "Step 1: Cleaning up..."
make cleanall > /dev/null 2>&1
make > /dev/null 2>&1

# Start user_1
echo "Step 2: Starting user_1..."
./editor user_1 > /tmp/user1.log 2>&1 &
USER1_PID=$!
sleep 3

# Start user_2
echo "Step 3: Starting user_2..."
./editor user_2 > /tmp/user2.log 2>&1 &
USER2_PID=$!
sleep 3

# Start user_3
echo "Step 4: Starting user_3..."
./editor user_3 > /tmp/user3.log 2>&1 &
USER3_PID=$!
sleep 3

echo ""
echo "=========================================="
echo "TEST 1: User Registration and Discovery"
echo "=========================================="

# Check if all document files were created
if [ -f "user_1_doc.txt" ] && [ -f "user_2_doc.txt" ] && [ -f "user_3_doc.txt" ]; then
    echo "✅ PASS: All user documents created"
else
    echo "❌ FAIL: Not all documents created"
fi

# Check initial content
CONTENT1=$(cat user_1_doc.txt)
CONTENT2=$(cat user_2_doc.txt)
CONTENT3=$(cat user_3_doc.txt)

if [ "$CONTENT1" == "$CONTENT2" ] && [ "$CONTENT2" == "$CONTENT3" ]; then
    echo "✅ PASS: All users have identical initial documents"
else
    echo "❌ FAIL: Initial documents differ"
fi

echo ""
echo "Initial document content:"
cat user_1_doc.txt
echo ""

echo "=========================================="
echo "TEST 2: Non-Conflicting Edits"
echo "=========================================="

# User 1 edits line 0
echo "Modifying user_1_doc.txt (Line 0)..."
sed -i '1s/Hello World/Hello Universe/' user_1_doc.txt
sleep 5

# User 2 edits line 1
echo "Modifying user_2_doc.txt (Line 1)..."
sed -i '2s/This is a collaborative editor/This is an amazing collaborative editor/' user_2_doc.txt
sleep 5

# Wait for synchronization
echo "Waiting for synchronization..."
sleep 3

# Check if changes propagated
echo ""
echo "After non-conflicting edits:"
echo "User 1 document:"
cat user_1_doc.txt
echo ""
echo "User 2 document:"
cat user_2_doc.txt
echo ""
echo "User 3 document:"
cat user_3_doc.txt
echo ""

# Verify synchronization
LINE0_U1=$(sed -n '1p' user_1_doc.txt)
LINE0_U2=$(sed -n '1p' user_2_doc.txt)
LINE0_U3=$(sed -n '1p' user_3_doc.txt)

LINE1_U1=$(sed -n '2p' user_1_doc.txt)
LINE1_U2=$(sed -n '2p' user_2_doc.txt)
LINE1_U3=$(sed -n '2p' user_3_doc.txt)

if [[ "$LINE0_U1" == *"Universe"* ]] && [[ "$LINE0_U2" == *"Universe"* ]] && [[ "$LINE0_U3" == *"Universe"* ]]; then
    echo "✅ PASS: User 1's edit (Line 0) propagated to all users"
else
    echo "❌ FAIL: User 1's edit did not propagate"
fi

if [[ "$LINE1_U1" == *"amazing"* ]] && [[ "$LINE1_U2" == *"amazing"* ]] && [[ "$LINE1_U3" == *"amazing"* ]]; then
    echo "✅ PASS: User 2's edit (Line 1) propagated to all users"
else
    echo "❌ FAIL: User 2's edit did not propagate"
fi

echo ""
echo "=========================================="
echo "TEST 3: Conflicting Edits (LWW Resolution)"
echo "=========================================="

# Both users edit the same line
echo "User 1 editing Line 2..."
sed -i '3s/Welcome to SyncText/Welcome to SyncText v1.0/' user_1_doc.txt
sleep 1

echo "User 2 editing Line 2 (later timestamp)..."
sleep 1
sed -i '3s/Welcome to SyncText.*/Welcome to SyncText v2.0/' user_2_doc.txt
sleep 5

# Wait for synchronization
echo "Waiting for conflict resolution..."
sleep 3

echo ""
echo "After conflicting edits:"
echo "User 1 document:"
cat user_1_doc.txt
echo ""
echo "User 2 document:"
cat user_2_doc.txt
echo ""
echo "User 3 document:"
cat user_3_doc.txt
echo ""

LINE2_U1=$(sed -n '3p' user_1_doc.txt)
LINE2_U2=$(sed -n '3p' user_2_doc.txt)
LINE2_U3=$(sed -n '3p' user_3_doc.txt)

if [ "$LINE2_U1" == "$LINE2_U2" ] && [ "$LINE2_U2" == "$LINE2_U3" ]; then
    echo "✅ PASS: All users converged to same state after conflict"
    if [[ "$LINE2_U1" == *"v2.0"* ]]; then
        echo "✅ PASS: Later timestamp (user_2) won the conflict"
    else
        echo "⚠️  WARNING: Conflict resolution may not follow LWW correctly"
    fi
else
    echo "❌ FAIL: Users did not converge after conflict"
fi

echo ""
echo "=========================================="
echo "TEST 4: Multiple Operations (Buffering)"
echo "=========================================="

echo "Making 5+ changes to test buffering and broadcasting..."

# Make multiple changes
sed -i '1s/.*/Line 0: Modified 1/' user_1_doc.txt
sleep 1
sed -i '2s/.*/Line 1: Modified 2/' user_1_doc.txt
sleep 1
sed -i '3s/.*/Line 2: Modified 3/' user_1_doc.txt
sleep 1
sed -i '4s/.*/Line 3: Modified 4/' user_1_doc.txt
sleep 1
sed -i '1s/.*/Line 0: Modified 5/' user_1_doc.txt
sleep 5

echo "Waiting for broadcast and synchronization..."
sleep 3

echo ""
echo "After multiple operations:"
echo "User 1 document:"
cat user_1_doc.txt
echo ""
echo "User 2 document:"
cat user_2_doc.txt
echo ""

CONTENT1=$(cat user_1_doc.txt)
CONTENT2=$(cat user_2_doc.txt)

if [ "$CONTENT1" == "$CONTENT2" ]; then
    echo "✅ PASS: Multiple operations synchronized correctly"
else
    echo "❌ FAIL: Multiple operations did not synchronize"
fi

echo ""
echo "=========================================="
echo "TEST SUMMARY"
echo "=========================================="
echo ""
echo "All tests completed!"
echo ""
echo "Check the logs for detailed information:"
echo "  - /tmp/user1.log"
echo "  - /tmp/user2.log"
echo "  - /tmp/user3.log"
echo ""

# Cleanup
echo "Cleaning up processes..."
kill $USER1_PID $USER2_PID $USER3_PID 2>/dev/null
sleep 2
pkill -f "./editor" 2>/dev/null

echo "=========================================="
echo "Testing Complete!"
echo "=========================================="
