#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>

#define AUTH_OK_MSG  "AUTH_OK\n"
#define AUTH_ERR_MSG "AUTH_ERR\n"
#define AUTH_MAX_LEN 256

int client_authenticate(int sock_fd, const char *password);

int send_all(int fd, const void *buf, size_t len);

#endif