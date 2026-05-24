COMPILER := gcc 
DEBUGFLAGS := -g
CFLAGS := $(DEBUGFLAGS) -c -std=c17 -Wall -Wextra -Wpedantic
LD_SERVER_FLAGS := -lm -lc
LD_CLIENT_FLAGS := -lc

PROFILER := valgrind
MEMCHECKFLAGS := --tool=memcheck --leak-check=yes --show-leak-kinds=all -s

SRC_DIR_NAME := src
BUILD_DIR_NAME := build 

SRC_DIR := ./src
BUILD_DIR := ./build

CLIENT_DIR_NAME := client
SERVER_DIR_NAME := server
SHARED_DIR_NAME := shared

CLIENT_SRC_DIR := $(SRC_DIR)/$(CLIENT_DIR_NAME)
SERVER_SRC_DIR := $(SRC_DIR)/$(SERVER_DIR_NAME)
SHARED_SRC_DIR := $(SRC_DIR)/$(SHARED_DIR_NAME)

CLIENT_SRCS := $(shell find $(CLIENT_SRC_DIR) -name "*.c")
SERVER_SRCS := $(shell find $(SERVER_SRC_DIR) -name "*.c")
SHARED_SRCS := $(shell find $(SHARED_SRC_DIR) -name "*.c")

CLIENT_OBJS := $(subst $(CLIENT_SRC_DIR), $(BUILD_DIR)/$(SRC_DIR_NAME)/$(CLIENT_DIR_NAME), $(CLIENT_SRCS:.c=.o))
SERVER_OBJS := $(subst $(SERVER_SRC_DIR), $(BUILD_DIR)/$(SRC_DIR_NAME)/$(SERVER_DIR_NAME), $(SERVER_SRCS:.c=.o))
SHARED_OBJS := $(subst $(SHARED_SRC_DIR), $(BUILD_DIR)/$(SRC_DIR_NAME)/$(SHARED_DIR_NAME), $(SHARED_SRCS:.c=.o))

CLIENT_APP := $(BUILD_DIR)/client
SERVER_APP := $(BUILD_DIR)/server

.PHONY: all run compile memcheck clear

all: compile
	@

compile: client server
	@

client: $(CLIENT_APP)
	@

$(CLIENT_APP): $(SHARED_OBJS) $(CLIENT_OBJS)
	$(COMPILER) $(LD_CLIENT_FLAGS) $^ -o $@
	@echo ""
	@echo "On successful compile, the client executable is found at ./build/client."
	@echo ""

server: $(SERVER_APP)
	@

$(SERVER_APP): $(SHARED_OBJS) $(SERVER_OBJS)
	$(COMPILER) $(LD_SERVER_FLAGS) $^ -o $@
	@echo ""
	@echo "On successful compile, the server executable is found at ./build/server."
	@echo ""

$(BUILD_DIR)/$(SRC_DIR_NAME)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	$(COMPILER) $(CFLAGS) $< -o $@

memcheck_client: client
	$(PROFILER) $(MEMCHECKFLAGS) $(CLIENT_APP)

memcheck_server: server
	$(PROFILER) $(MEMCHECKFLAGS) $(SERVER_APP)

clear:
	rm -rf ./build/*
	-rm vgcore.*
