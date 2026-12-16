#ifndef HANDLERS_H
#define HANDLERS_H

int client_authenticate(int sock_fd, const char *password);

int server_authenticate(int client_fd, const char *password);

void handle_client(int client_fd, const char *password, const char *root);

#endif