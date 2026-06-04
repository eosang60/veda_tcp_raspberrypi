CC ?= gcc

BUILD_DIR := build
EXEC_DIR := exec
LIB_DIR := $(EXEC_DIR)/lib

CLIENT_DIR := code/client
SERVER_DIR := code/server
COMMON_DIR := $(SERVER_DIR)/common
INCLUDE_DIR := $(SERVER_DIR)/include
LIBSRC_DIR := $(SERVER_DIR)/libs

CFLAGS ?= -Wall -Wextra -O2 -g
CPPFLAGS := -I$(INCLUDE_DIR)
PICFLAGS := -fPIC

SERVER_OBJS := \
	$(BUILD_DIR)/server.o \
	$(BUILD_DIR)/network.o \
	$(BUILD_DIR)/daemonise.o \
	$(BUILD_DIR)/device_manager.o \
	$(BUILD_DIR)/status_http.o \
	$(BUILD_DIR)/protocol.o

CLIENT_OBJS := \
	$(BUILD_DIR)/client.o \
	$(BUILD_DIR)/protocol.o

COMMON_PIC_OBJ := $(BUILD_DIR)/protocol.pic.o

PLUGINS := \
	$(LIB_DIR)/libled.so \
	$(LIB_DIR)/libbuzzer.so \
	$(LIB_DIR)/liblight.so \
	$(LIB_DIR)/libsevenseg.so

.PHONY: all clean dirs server client plugins

all: dirs $(EXEC_DIR)/server $(EXEC_DIR)/client $(PLUGINS)

server: dirs $(EXEC_DIR)/server $(PLUGINS)

client: dirs $(EXEC_DIR)/client

plugins: dirs $(PLUGINS)

dirs:
	mkdir -p $(BUILD_DIR) $(EXEC_DIR) $(LIB_DIR)

$(EXEC_DIR)/server: $(SERVER_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ -pthread -ldl

$(EXEC_DIR)/client: $(CLIENT_OBJS)
	$(CC) $(CFLAGS) -o $@ $^

$(BUILD_DIR)/server.o: $(SERVER_DIR)/server.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/network.o: $(SERVER_DIR)/network.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/daemonise.o: $(SERVER_DIR)/daemonise.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/device_manager.o: $(SERVER_DIR)/device_manager.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/status_http.o: $(SERVER_DIR)/status_http.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/client.o: $(CLIENT_DIR)/client.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/protocol.o: $(COMMON_DIR)/protocol.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/protocol.pic.o: $(COMMON_DIR)/protocol.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PICFLAGS) -c $< -o $@

$(LIB_DIR)/lib%.so: $(LIBSRC_DIR)/%.c $(COMMON_PIC_OBJ)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PICFLAGS) -shared -o $@ $< $(COMMON_PIC_OBJ) -pthread -lwiringPi

clean:
	rm -rf $(BUILD_DIR) $(EXEC_DIR)/server $(EXEC_DIR)/client $(LIB_DIR)/*.so
