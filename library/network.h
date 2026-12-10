#ifndef NETWORK_H
#define NETWORK_H

#include <sys/socket.h>

int send_all(int fd, const void *buf, size_t len);

int recv_line(int fd, char *buf, size_t max_len);

#endif