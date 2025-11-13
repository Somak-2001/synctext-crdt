# Makefile for SyncText - CRDT-Based Collaborative Text Editor

CC = gcc
CFLAGS = -Wall -Wextra -pthread -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE
LDFLAGS = -pthread -lrt

# Target executable
TARGET = editor

# Source files
SRCS = editor.c user_management.c file_monitor.c message_queue.c crdt_merge.c utils.c

# Object files
OBJS = $(SRCS:.c=.o)

# Header files
HEADERS = common.h

# Default target
all: $(TARGET)

# Build the editor executable
$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)
	@echo "Build complete! Run with: ./$(TARGET) <user_id>"

# Compile source files to object files
%.o: %.c $(HEADERS)
	$(CC) $(CFLAGS) -c $< -o $@

# Clean build artifacts
clean:
	rm -f $(OBJS) $(TARGET)
	rm -f *_doc.txt
	@echo "Cleaned build artifacts and document files"

# Clean everything including shared memory and message queues
cleanall: clean
	@echo "Cleaning shared memory and message queues..."
	@rm -f /dev/shm/synctext_registry 2>/dev/null || true
	@rm -f /dev/mqueue/queue_* 2>/dev/null || true
	@echo "Full cleanup complete"

# Run with user_1 (for testing)
run1:
	./$(TARGET) user_1

# Run with user_2 (for testing)
run2:
	./$(TARGET) user_2

# Run with user_3 (for testing)
run3:
	./$(TARGET) user_3

# Help target
help:
	@echo "SyncText Makefile Commands:"
	@echo "  make          - Build the editor"
	@echo "  make clean    - Remove build artifacts and document files"
	@echo "  make cleanall - Remove everything including shared memory"
	@echo "  make run1     - Run editor as user_1"
	@echo "  make run2     - Run editor as user_2"
	@echo "  make run3     - Run editor as user_3"
	@echo "  make help     - Show this help message"
	@echo ""
	@echo "Usage: ./editor <user_id>"
	@echo "Example: ./editor user_1"

.PHONY: all clean cleanall run1 run2 run3 help
