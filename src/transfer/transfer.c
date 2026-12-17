#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../library/network.h"
#include "transfer.h"
#include "compress.h"

#define TRANSFER_NAME_MAX 255
#define TRANSFER_PATH_MAX 4096
#define ZHEADER_SIZE 8  

static int get_file_size(const char *path, unsigned long long *size) {
    struct stat info;

    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0) {
        return -1;
    }

    *size = (unsigned long long)info.st_size;
    return 0;
}

static const char *file_name(const char *path) {
    const char *name = path;
    const char *separator = strrchr(name, '/');

    if (separator != NULL) {
        name = separator + 1;
    }
    separator = strrchr(name, '\\');
    if (separator != NULL) {
        name = separator + 1;
    }

    return name;
}

static int valid_file_name(const char *name) {
    size_t length;
    size_t i;

    if (name == NULL || name[0] == '\0') {
        return 0;
    }

    length = strlen(name);
    if (length > TRANSFER_NAME_MAX || strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0) {
        return 0;
    }

    for (i = 0; i < length; i++) {
        unsigned char character = (unsigned char)name[i];
        if (character < 32 || character == 127 || character == '/' ||
            character == '\\' || character == ':') {
            return 0;
        }
    }

    return 1;
}

static int make_server_path(char *path, size_t path_size, const char *root, const char *name) {
    size_t root_length;
    int result;

    if (root == NULL || !valid_file_name(name)) {
        return -1;
    }

    root_length = strlen(root);
    result = snprintf(path, path_size, "%s%s%s", root, root_length > 0 && root[root_length - 1] == '/' ? "" : "/", name);
    return result < 0 || (size_t)result >= path_size ? -1 : 0;
}

static int send_chunk(const void *data, size_t size, void *context) {
    int socket_fd = *(int *)context;
    return send_all(socket_fd, data, size);
}

static int send_line(int socket_fd, const char *line) {
    return send_all(socket_fd, line, strlen(line));
}

static int format_size_line(char *buffer, size_t buffer_size,
                            const char *prefix, unsigned long long size) {
    char digits[20];
    size_t digit_count = 0;
    size_t prefix_length = strlen(prefix);
    size_t i;

    do {
        digits[digit_count++] = (char)('0' + size % 10);
        size /= 10;
    } while (size > 0);

    if (prefix_length + digit_count + 2 > buffer_size) {
        return -1;
    }

    memcpy(buffer, prefix, prefix_length);
    for (i = 0; i < digit_count; i++) {
        buffer[prefix_length + i] = digits[digit_count - i - 1];
    }
    buffer[prefix_length + digit_count] = '\n';
    buffer[prefix_length + digit_count + 1] = '\0';

    return (int)(prefix_length + digit_count + 1);
}

static int read_transfer_size(const char *text, unsigned long long *size) {
    char *end;
    const char *digit;

    if (text == NULL || text[0] == '\0') {
        return -1;
    }
    for (digit = text; *digit != '\0'; digit++) {
        if (*digit < '0' || *digit > '9') {
            return -1;
        }
    }

    errno = 0;
    *size = strtoull(text, &end, 10);
    return errno != 0 || end == text || *end != '\0' ? -1 : 0;
}


static void put_u32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static uint32_t get_u32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

typedef struct {
    int socket_fd;
    unsigned char *out;
    size_t out_capacity;
    unsigned long long compressed_total;
} zsend_context_t;

/* Callback appelé par chunk_file : compresse un bloc puis l'envoie. */
static int send_compressed_chunk(const void *data, size_t size, void *context) {
    zsend_context_t *ctx = context;
    unsigned char header[ZHEADER_SIZE];
    size_t out_size = ctx->out_capacity;

    if (compress_chunk(data, size, ctx->out, &out_size) != 0) {
        return -1;
    }
    put_u32(header, (uint32_t)size);
    put_u32(header + 4, (uint32_t)out_size);

    if (send_all(ctx->socket_fd, header, sizeof(header)) < 0 ||
        send_all(ctx->socket_fd, ctx->out, out_size) < 0) {
        return -1;
    }
    ctx->compressed_total += out_size;
    return 0;
}

static int send_compressed_file(int socket_fd, const char *path, unsigned long long size) {
    zsend_context_t ctx;
    unsigned char end_marker[ZHEADER_SIZE] = {0};
    int result;

    ctx.socket_fd = socket_fd;
    ctx.out_capacity = compress_bound_size(CHUNK_SIZE);
    ctx.compressed_total = 0;
    ctx.out = malloc(ctx.out_capacity);
    if (ctx.out == NULL) {
        return -1;
    }

    result = chunk_file(path, send_compressed_chunk, &ctx);
    free(ctx.out);
    if (result != 0 || send_all(socket_fd, end_marker, sizeof(end_marker)) < 0) {
        return -1;
    }

    printf("Compression : %llu -> %llu octets\n", size, ctx.compressed_total);
    return 0;
}

static int receive_compressed_file(int socket_fd, FILE *file, unsigned long long expected) {
    size_t max_packed = compress_bound_size(CHUNK_SIZE);
    unsigned char *in = malloc(max_packed);
    unsigned char *out = malloc(CHUNK_SIZE);
    unsigned long long total = 0;
    int result = -1;

    if (in == NULL || out == NULL) {
        goto end;
    }

    for (;;) {
        unsigned char header[ZHEADER_SIZE];
        uint32_t original, packed;
        size_t out_size;

        if (recv_all(socket_fd, header, sizeof(header)) != 0) {
            goto end;
        }
        original = get_u32(header);
        packed = get_u32(header + 4);

        if (original == 0 && packed == 0) {          /* marqueur de fin */
            result = (total == expected) ? 0 : -1;
            goto end;
        }
        /* On ne fait jamais confiance aux tailles recues */
        if (original == 0 || original > CHUNK_SIZE || packed == 0 || packed > max_packed) {
            goto end;
        }
        if (recv_all(socket_fd, in, packed) != 0) {
            goto end;
        }

        out_size = CHUNK_SIZE;
        if (decompress_chunk(in, packed, out, &out_size) != 0 || out_size != original ||
            fwrite(out, 1, out_size, file) != out_size) {
            goto end;
        }
        total += out_size;
        if (total > expected) {
            goto end;
        }
    }

end:
    free(in);
    free(out);
    return result;
}

static int upload_common(int socket_fd, const char *path, int compressed) {
    char header[64];
    char reply[64];
    unsigned long long size;
    int header_length;

    if (socket_fd < 0 || path == NULL || !valid_file_name(file_name(path)) || get_file_size(path, &size) != 0) {
        fprintf(stderr, "Erreur : fichier source invalide\n");
        return -1;
    }

    if (send_line(socket_fd, compressed ? "UPLOADZ\n" : "UPLOAD\n") < 0 || send_line(socket_fd, file_name(path)) < 0 || send_line(socket_fd, "\n") < 0) {
        fprintf(stderr, "Erreur : envoi de la commande impossible\n");
        return -1;
    }

    header_length = format_size_line(header, sizeof(header), "", size);
    if (header_length < 0 || send_all(socket_fd, header, (size_t)header_length) < 0 || recv_line(socket_fd, reply, sizeof(reply)) < 0 || strcmp(reply, "READY") != 0) {
        fprintf(stderr, "Erreur : le serveur refuse le transfert\n");
        return -1;
    }

    if (compressed) {
        if (send_compressed_file(socket_fd, path, size) != 0) {
            return -1;
        }
    } else if (chunk_file(path, send_chunk, &socket_fd) != 0) {
        return -1;
    }

    if (recv_line(socket_fd, reply, sizeof(reply)) < 0 || strcmp(reply, "DONE") != 0) {
        fprintf(stderr, "Erreur : envoi du fichier incomplet\n");
        return -1;
    }

    return 0;
}

int upload_file(int socket_fd, const char *path) {
    return upload_common(socket_fd, path, 0);
}

int upload_file_compressed(int socket_fd, const char *path) {
    return upload_common(socket_fd, path, 1);
}

int download_file(int socket_fd, const char *remote_path, const char *local_path) {
    char reply[64];
    unsigned long long remaining;
    FILE *file;
    const char *name;

    if (socket_fd < 0 || remote_path == NULL || local_path == NULL) {
        fprintf(stderr, "Erreur : argument invalide\n");
        return -1;
    }

    name = file_name(remote_path);
    if (!valid_file_name(name) || send_line(socket_fd, "DOWNLOAD\n") < 0 || send_line(socket_fd, name) < 0 || send_line(socket_fd, "\n") < 0) {
        fprintf(stderr, "Erreur : demande de telechargement invalide\n");
        return -1;
    }

    if (recv_line(socket_fd, reply, sizeof(reply)) < 0 || strncmp(reply, "OK ", 3) != 0 || read_transfer_size(reply + 3, &remaining) != 0) {
        fprintf(stderr, "Erreur : fichier introuvable sur le serveur\n");
        return -1;
    }

    file = fopen(local_path, "wb");
    if (file == NULL) {
        send_line(socket_fd, "ERR\n");
        fprintf(stderr, "Erreur : impossible de creer le fichier local\n");
        return -1;
    }

    if (send_line(socket_fd, "READY\n") < 0) {
        fclose(file);
        fprintf(stderr, "Erreur : connexion interrompue\n");
        return -1;
    }

    while (remaining > 0) {
        unsigned char buffer[CHUNK_SIZE];
        size_t chunk_size = remaining > sizeof(buffer) ? sizeof(buffer) : (size_t)remaining;

        if (recv_all(socket_fd, buffer, chunk_size) != 0 ||
            fwrite(buffer, 1, chunk_size, file) != chunk_size) {
            fclose(file);
            fprintf(stderr, "Erreur : reception du fichier interrompue\n");
            return -1;
        }
        remaining -= chunk_size;
    }

    if (fclose(file) != 0 || recv_line(socket_fd, reply, sizeof(reply)) < 0 || strcmp(reply, "DONE") != 0) {
        fprintf(stderr, "Erreur : telechargement incomplet\n");
        return -1;
    }

    return 0;
}

int handle_file_transfer(int socket_fd, const char *command, const char *root) {
    char name[TRANSFER_NAME_MAX + 1];
    char size_line[64];
    char path[TRANSFER_PATH_MAX];
    unsigned long long remaining;
    FILE *file;
    int compressed = strcmp(command, "UPLOADZ") == 0;

    if (recv_line(socket_fd, name, sizeof(name)) < 0 ||
        !valid_file_name(name) ||
        make_server_path(path, sizeof(path), root, name) != 0) {
        send_line(socket_fd, "ERR\n");
        fprintf(stderr, "Erreur : nom de fichier invalide\n");
        return -1;
    }

    if (strcmp(command, "UPLOAD") == 0 || compressed) {
        if (recv_line(socket_fd, size_line, sizeof(size_line)) < 0 ||
            read_transfer_size(size_line, &remaining) != 0) {
            send_line(socket_fd, "ERR\n");
            fprintf(stderr, "Erreur : taille de fichier invalide\n");
            return -1;
        }

        file = fopen(path, "wb");
        if (file == NULL) {
            send_line(socket_fd, "ERR\n");
            fprintf(stderr, "Erreur : impossible de creer le fichier serveur\n");
            return -1;
        }

        if (send_line(socket_fd, "READY\n") < 0) {
            fclose(file);
            return -1;
        }

        if (compressed) {
            if (receive_compressed_file(socket_fd, file, remaining) != 0) {
                fclose(file);
                fprintf(stderr, "Erreur : reception compressee interrompue\n");
                return -1;
            }
        } else {
            while (remaining > 0) {
                unsigned char buffer[CHUNK_SIZE];
                size_t chunk_size = remaining > sizeof(buffer)
                                        ? sizeof(buffer)
                                        : (size_t)remaining;

                if (recv_all(socket_fd, buffer, chunk_size) != 0 ||
                    fwrite(buffer, 1, chunk_size, file) != chunk_size) {
                    fclose(file);
                    fprintf(stderr, "Erreur : reception du fichier interrompue\n");
                    return -1;
                }
                remaining -= chunk_size;
            }
        }

        if (fclose(file) != 0 || send_line(socket_fd, "DONE\n") < 0) {
            fprintf(stderr, "Erreur : ecriture du fichier serveur impossible\n");
            return -1;
        }
        return 0;
    }

    if (strcmp(command, "DOWNLOAD") == 0) {
        char response[64];
        unsigned long long size;
        int response_length;

        if (get_file_size(path, &size) != 0) {
            send_line(socket_fd, "ERR\n");
            fprintf(stderr, "Erreur : fichier introuvable sur le serveur\n");
            return -1;
        }

        response_length = format_size_line(response, sizeof(response), "OK ", size);
        if (response_length < 0 ||
            send_all(socket_fd, response, (size_t)response_length) < 0) {
            return -1;
        }

        if (recv_line(socket_fd, size_line, sizeof(size_line)) < 0 ||
            strcmp(size_line, "READY") != 0) {
            return -1;
        }

        if (chunk_file(path, send_chunk, &socket_fd) != 0 ||
            send_line(socket_fd, "DONE\n") < 0) {
            fprintf(stderr, "Erreur : envoi du fichier impossible\n");
            return -1;
        }
        return 0;
    }

    send_line(socket_fd, "ERR\n");
    fprintf(stderr, "Erreur : commande de transfert inconnue\n");
    return -1;
}
