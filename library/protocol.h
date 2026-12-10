#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>

#define AUTH_OK_MSG  "AUTH_OK\n"
#define AUTH_ERR_MSG "AUTH_ERR\n"
#define AUTH_MAX_LEN 256
#define BUF_SIZE 1024

int send_all(int fd, const void *buf, size_t len);

int recv_line(int fd, char *buf, size_t max_len);

int client_authenticate(int sock_fd, const char *password);

int server_authenticate(int client_fd, const char *password);

void handle_client(int client_fd, const char *password);

#endif