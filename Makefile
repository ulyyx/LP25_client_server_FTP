CC = gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2 -D_POSIX_C_SOURCE=200112L -Isrc/library
LDLIBS = -lz

BIN_DIR = bin
CLIENT_SOURCES = src/client/main_client.c src/handler/handlers.c src/network/network.c src/transfer/chunk.c src/transfer/transfer.c src/transfer/compress.c
SERVER_SOURCES = src/server/main_server.c src/handler/handlers.c src/network/network.c src/transfer/chunk.c src/transfer/transfer.c src/transfer/compress.c
CLIENT_OBJECTS = $(patsubst src/%,$(BIN_DIR)/%,$(CLIENT_SOURCES:.c=.o))
SERVER_OBJECTS = $(patsubst src/%,$(BIN_DIR)/%,$(SERVER_SOURCES:.c=.o))
DEPFILES = $(sort $(CLIENT_OBJECTS:.o=.d) $(SERVER_OBJECTS:.o=.d))
TARGETS = $(BIN_DIR)/client_app $(BIN_DIR)/server_app
OUTPUTS = client_app server_app

.PHONY: all clean

all: $(TARGETS)

$(BIN_DIR)/client_app: $(CLIENT_OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

$(BIN_DIR)/server_app: $(SERVER_OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

$(BIN_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -MF $(@:.o=.d) -c -o $@ $<

clean:
	rm -f $(sort $(TARGETS) $(CLIENT_OBJECTS) $(SERVER_OBJECTS) $(DEPFILES) $(OUTPUTS))

-include $(DEPFILES)