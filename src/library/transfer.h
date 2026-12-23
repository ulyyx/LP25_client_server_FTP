#ifndef TRANSFER_H
#define TRANSFER_H

#include <stddef.h>

#define CHUNK_SIZE (64 * 1024)

typedef int (*chunk_callback)(const void *data, size_t size, void *context);

typedef enum {
    TRANSFER_UPLOAD,
    TRANSFER_DOWNLOAD,
    TRANSFER_REMOVE
} transfer_action_t;

int chunk_file(const char *path, chunk_callback callback, void *context);

int upload_file(int socket_fd, const char *path);

int download_file(int socket_fd, const char *remote_path, const char *local_path);

int transfer_path(int socket_fd, transfer_action_t action,
                  const char *source, const char *destination);

int handle_file_transfer(int socket_fd, const char *command, const char *root);

int remove_remote(int socket_fd, const char *name);

#endif
