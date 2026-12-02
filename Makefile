CC = gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2

CLIENT = client_app
SERVER = server_app

.PHONY: all clean

all: $(CLIENT) $(SERVER)

$(CLIENT): client/main_client.c
	$(CC) $(CFLAGS) -D_POSIX_C_SOURCE=200112L -o $@ $<

$(SERVER): server/main_server.c
	$(CC) $(CFLAGS) -D_POSIX_C_SOURCE=200112L -o $@ $<

clean:
	rm -f $(CLIENT) $(SERVER)