#!/bin/bash

# Demo script for SyncText
# This script demonstrates how to test the collaborative editor

echo "=========================================="
echo "SyncText - CRDT Collaborative Text Editor"
echo "=========================================="
echo ""
echo "This demo will guide you through testing the system."
echo ""

# Clean up any previous runs
echo "Cleaning up previous runs..."
make cleanall > /dev/null 2>&1

# Build the project
echo "Building the project..."
make clean > /dev/null 2>&1
make > /dev/null 2>&1

if [ ! -f "./editor" ]; then
    echo "ERROR: Build failed!"
    exit 1
fi

echo "Build successful!"
echo ""
echo "=========================================="
echo "How to Test:"
echo "=========================================="
echo ""
echo "1. Open 3 separate terminals"
echo ""
echo "2. In Terminal 1, run:"
echo "   ./editor user_1"
echo ""
echo "3. In Terminal 2, run:"
echo "   ./editor user_2"
echo ""
echo "4. In Terminal 3, run:"
echo "   ./editor user_3"
echo ""
echo "5. Edit the files:"
echo "   - Open user_1_doc.txt in any text editor"
echo "   - Open user_2_doc.txt in another editor"
echo "   - Make changes and save"
echo ""
echo "6. Watch the terminals update automatically!"
echo ""
echo "=========================================="
echo "Test Scenarios:"
echo "=========================================="
echo ""
echo "Test 1: Non-Conflicting Edits"
echo "  - User 1: Edit line 0"
echo "  - User 2: Edit line 1"
echo "  - Both should see both changes"
echo ""
echo "Test 2: Conflicting Edits"
echo "  - User 1: Edit line 0 at 10:00:00"
echo "  - User 2: Edit line 0 at 10:00:01"
echo "  - User 2's change should win (later timestamp)"
echo ""
echo "Test 3: Multiple Operations"
echo "  - Make 5+ changes in one file"
echo "  - Watch broadcasting happen after 5 operations"
echo ""
echo "=========================================="
echo "Ready to start!"
echo "=========================================="
echo ""
echo "Press Enter to continue..."
read

echo "Starting user_1 in this terminal..."
echo "Open 2 more terminals and run user_2 and user_3"
echo ""
sleep 2

./editor user_1
