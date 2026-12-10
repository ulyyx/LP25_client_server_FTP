CC = gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2 -D_POSIX_C_SOURCE=200112L -Ilibrary

.PHONY: all clean

all: client_app server_app

client_app: client/main_client.c handler/handlers.c library/client.h library/protocol.h
	$(CC) $(CFLAGS) -o $@ client/main_client.c handler/handlers.c

server_app: server/main_server.c handler/handlers.c library/server.h library/protocol.h
	$(CC) $(CFLAGS) -o $@ server/main_server.c handler/handlers.c

clean:
	rm -f client_app server_app