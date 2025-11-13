#!/bin/bash

echo "=========================================="
echo "Simple Test - SyncText"
echo "=========================================="
echo ""

# Clean up
make cleanall > /dev/null 2>&1
make > /dev/null 2>&1

echo "Starting user_1..."
./editor user_1 > /tmp/user1.log 2>&1 &
USER1_PID=$!
sleep 4

echo "Starting user_2..."
./editor user_2 > /tmp/user2.log 2>&1 &
USER2_PID=$!
sleep 4

echo ""
echo "Initial documents created:"
echo "User 1:"
cat user_1_doc.txt
echo ""
echo "User 2:"
cat user_2_doc.txt
echo ""

echo "=========================================="
echo "TEST 1: Simple Edit from User 1"
echo "=========================================="

# User 1 makes a simple edit
echo "User 1 editing Line 0..."
echo "Hi World" > /tmp/temp_line.txt
sed -i '1c\Hi World' user_1_doc.txt
sleep 8

echo ""
echo "After User 1 edit:"
echo "User 1 document:"
cat user_1_doc.txt
echo ""
echo "User 2 document:"
cat user_2_doc.txt
echo ""

# Check if synchronized
LINE0_U1=$(sed -n '1p' user_1_doc.txt)
LINE0_U2=$(sed -n '1p' user_2_doc.txt)

if [ "$LINE0_U1" == "$LINE0_U2" ]; then
    echo "✅ PASS: Documents synchronized"
else
    echo "❌ FAIL: Documents not synchronized"
    echo "  User 1 Line 0: $LINE0_U1"
    echo "  User 2 Line 0: $LINE0_U2"
fi

echo ""
echo "=========================================="
echo "TEST 2: Edit from User 2"
echo "=========================================="

# User 2 makes an edit
echo "User 2 editing Line 1..."
sed -i '2c\This is a great collaborative editor' user_2_doc.txt
sleep 8

echo ""
echo "After User 2 edit:"
echo "User 1 document:"
cat user_1_doc.txt
echo ""
echo "User 2 document:"
cat user_2_doc.txt
echo ""

# Check if synchronized
LINE1_U1=$(sed -n '2p' user_1_doc.txt)
LINE1_U2=$(sed -n '2p' user_2_doc.txt)

if [ "$LINE1_U1" == "$LINE1_U2" ]; then
    echo "✅ PASS: Documents synchronized"
else
    echo "❌ FAIL: Documents not synchronized"
    echo "  User 1 Line 1: $LINE1_U1"
    echo "  User 2 Line 1: $LINE1_U2"
fi

echo ""
echo "=========================================="
echo "Logs:"
echo "=========================================="
echo ""
echo "User 1 log (last 20 lines):"
tail -20 /tmp/user1.log
echo ""
echo "User 2 log (last 20 lines):"
tail -20 /tmp/user2.log

# Cleanup
echo ""
echo "Cleaning up..."
kill $USER1_PID $USER2_PID 2>/dev/null
sleep 2

echo "=========================================="
echo "Test Complete!"
echo "=========================================="
