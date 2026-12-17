#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../library/network.h"
#include "transfer.h"
#include <dirent.h>
#include <unistd.h>


#define TRANSFER_NAME_MAX 255
#define TRANSFER_PATH_MAX 4096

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

static int remove_tree(const char *path) {
    struct stat info;
    struct dirent *entry;
    DIR *dir;
    int result = 0;

    if (lstat(path, &info) != 0) {
        return -1;
    }
    if (S_ISLNK(info.st_mode)) {
        return unlink(path);
    }
    if ((info.st_mode & S_IWUSR) == 0) {
        return -1;
    }
    if (!S_ISDIR(info.st_mode)) {
        return S_ISREG(info.st_mode) ? unlink(path) : -1;
    }

    dir = opendir(path);
    if (dir == NULL) {
        return -1;
    }
    while ((entry = readdir(dir)) != NULL) {
        char child[TRANSFER_PATH_MAX];
        int length;

        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        length = snprintf(child, sizeof(child), "%s/%s", path, entry->d_name);
        if (length < 0 || (size_t)length >= sizeof(child) || remove_tree(child) != 0) {
            result = -1;
        }
    }
    closedir(dir);

    return result == 0 ? rmdir(path) : -1;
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

int upload_file(int socket_fd, const char *path) {
    char header[64];
    char reply[64];
    unsigned long long size;
    int header_length;

    if (socket_fd < 0 || path == NULL || !valid_file_name(file_name(path)) || get_file_size(path, &size) != 0) {
        fprintf(stderr, "Erreur : fichier source invalide\n");
        return -1;
    }

    if (send_line(socket_fd, "UPLOAD\n") < 0 || send_line(socket_fd, file_name(path)) < 0 || send_line(socket_fd, "\n") < 0) {
        fprintf(stderr, "Erreur : envoi de la commande impossible\n");
        return -1;
    }

    header_length = format_size_line(header, sizeof(header), "", size);
    if (header_length < 0 || send_all(socket_fd, header, (size_t)header_length) < 0 || recv_line(socket_fd, reply, sizeof(reply)) < 0 || strcmp(reply, "READY") != 0) {
        fprintf(stderr, "Erreur : le serveur refuse le transfert\n");
        return -1;
    }

    if (chunk_file(path, send_chunk, &socket_fd) != 0) {
        return -1;
    }

    if (recv_line(socket_fd, reply, sizeof(reply)) < 0 || strcmp(reply, "DONE") != 0) {
        fprintf(stderr, "Erreur : envoi du fichier incomplet\n");
        return -1;
    }

    return 0;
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

int remove_remote(int socket_fd, const char *name) {
    char reply[64];

    /* Pas de file_name() ici : "dossier/x" ne doit pas supprimer "x". */
    if (socket_fd < 0 || !valid_file_name(name)) {
        fprintf(stderr, "Erreur : nom invalide : %s\n", name ? name : "(aucun)");
        return -1;
    }

    if (send_line(socket_fd, "REMOVE\n") < 0 || send_line(socket_fd, name) < 0 ||
        send_line(socket_fd, "\n") < 0 ||
        recv_line(socket_fd, reply, sizeof(reply)) < 0) {
        fprintf(stderr, "Erreur : connexion interrompue\n");
        return -1;
    }

    if (strcmp(reply, "DONE") != 0) {
        fprintf(stderr, "Erreur : suppression refusee ou impossible : %s\n", name);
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

    if (recv_line(socket_fd, name, sizeof(name)) < 0 ||
        !valid_file_name(name) ||
        make_server_path(path, sizeof(path), root, name) != 0) {
        send_line(socket_fd, "ERR\n");
        fprintf(stderr, "Erreur : nom de fichier invalide\n");
        return -1;
    }

    if (strcmp(command, "REMOVE") == 0) {
        if (remove_tree(path) != 0) {
            fprintf(stderr, "Erreur : suppression impossible : %s\n", name);
            /* Un refus ne coupe pas la connexion. */
            return send_line(socket_fd, "ERR\n");
        }
        printf("Supprime : %s\n", name);
        fflush(stdout);
        return send_line(socket_fd, "DONE\n");
    }


    if (strcmp(command, "UPLOAD") == 0) {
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
