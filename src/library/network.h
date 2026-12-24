#ifndef NETWORK_H
#define NETWORK_H

#include <stddef.h>

int network_connect_to_server(const char *host, const char *port);
int network_create_listener(const char *port);
int network_accept_client(int server_fd);
int network_close_socket(int fd);
int network_ignore_sigpipe(void);
int network_install_sigint_handler(void);
int network_stop_requested(void);

int send_all(int fd, const void *buf, size_t len);

int recv_all(int fd, void *buf, size_t len);

int recv_line(int fd, char *buf, size_t max_len);

#endif