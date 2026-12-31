#ifndef HANDLERS_H
#define HANDLERS_H

int client_authenticate(int sock_fd, const char *username, const char *password);

int server_authenticate(int client_fd, const char *password, const char *root,
                       char *user_root, size_t user_root_size);

void handle_client(int client_fd, const char *password, const char *root);

#endif