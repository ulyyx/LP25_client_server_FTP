#ifndef HANDLERS_H
#define HANDLERS_H

#include <stddef.h>
#include "animations.h"
#include "ui.h"

int client_authenticate(int sock_fd, const char *username, const char *password);

int server_authenticate(int client_fd, const char *password, const char *root,char *user_root, size_t user_root_size);


void handle_client(int client_fd, const char *password, const char *root);
void handle_client_with_root(int client_fd, const char *password, const char *root);

int ftp_client_list(int sock_fd, char ***entries, size_t *count);
void ftp_client_free_list(char **entries, size_t count);

int ftp_client_upload(int sock_fd, const char *local_path, int compressed, ui_context_t *ui, anim_mode_t mode);
int ftp_client_download(int sock_fd, const char *remote_name, const char *local_dest_path, ui_context_t *ui);
int ftp_client_remove(int sock_fd, const char *remote_name);

#endif
