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

struct remote_entry {
    char type;
    char name[TRANSFER_NAME_MAX + 1];
    struct remote_entry *next;
};

static int get_file_size(const char *path, unsigned long long *size) {
    struct stat info;

    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0) {
        return -1;
    }

    *size = (unsigned long long)info.st_size;
    return 0;
}

static int file_name(const char *path, char *name, size_t name_size) {
    size_t length;
    size_t start;
    size_t name_length;

    if (path == NULL || name == NULL || name_size == 0) {
        return -1;
    }
    length = strlen(path);
    while (length > 0 && (path[length - 1] == '/' || path[length - 1] == '\\')) {
        length--;
    }
    start = length;
    while (start > 0 && path[start - 1] != '/' && path[start - 1] != '\\') {
        start--;
    }
    name_length = length - start;
    if (name_length == 0 || name_length >= name_size) {
        return -1;
    }
    memcpy(name, path + start, name_length);
    name[name_length] = '\0';
    return 0;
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

static int valid_relative_path(const char *path) {
    const char *segment;
    const char *cursor;

    if (path == NULL || path[0] == '\0' || strlen(path) >= TRANSFER_PATH_MAX ||
        path[0] == '/' || path[0] == '\\') {
        return 0;
    }
    segment = path;
    for (cursor = path; ; cursor++) {
        unsigned char character = (unsigned char)*cursor;
        if (character == '/' || character == '\0') {
            size_t length = (size_t)(cursor - segment);
            if (length == 0 || length > TRANSFER_NAME_MAX ||
                (length == 1 && segment[0] == '.') ||
                (length == 2 && segment[0] == '.' && segment[1] == '.')) {
                return 0;
            }
            if (character == '\0') {
                return 1;
            }
            segment = cursor + 1;
        } else if (character < 32 || character == 127 || character == '\\' ||
                   character == ':') {
            return 0;
        }
    }
}

static int make_server_path(char *path, size_t path_size, const char *root, const char *name) {
    size_t root_length;
    const char *separator;
    int result;

    if (root == NULL || !valid_relative_path(name)) {
        return -1;
    }

    root_length = strlen(root);
    for (separator = strchr(name, '/'); separator != NULL;
         separator = strchr(separator + 1, '/')) {
        char parent[TRANSFER_PATH_MAX];
        struct stat info;
        size_t segment_length = (size_t)(separator - name);

        result = snprintf(parent, sizeof(parent), "%s%s%.*s", root,
                          root_length > 0 && root[root_length - 1] == '/'
                              ? "" : "/",
                          (int)segment_length, name);
        if (result < 0 || (size_t)result >= sizeof(parent) ||
            lstat(parent, &info) != 0 || !S_ISDIR(info.st_mode) ||
            S_ISLNK(info.st_mode)) {
            return -1;
        }
    }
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

static int upload_file_to(int socket_fd, const char *path, const char *remote_path) {
    char header[64];
    char reply[64];
    unsigned long long size;
    int header_length;

    if (socket_fd < 0 || path == NULL || !valid_relative_path(remote_path) ||
        get_file_size(path, &size) != 0) {
        fprintf(stderr, "Erreur : fichier source invalide\n");
        return -1;
    }

    if (send_line(socket_fd, "UPLOAD\n") < 0 || send_line(socket_fd, remote_path) < 0 || send_line(socket_fd, "\n") < 0) {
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

int upload_file(int socket_fd, const char *path) {
    char name[TRANSFER_NAME_MAX + 1];

    if (file_name(path, name, sizeof(name)) != 0) {
        fprintf(stderr, "Erreur : fichier source invalide\n");
        return -1;
    }
    return upload_file_to(socket_fd, path, name);
}

static int download_file_from(int socket_fd, const char *remote_path, const char *local_path) {
    char reply[64];
    unsigned long long remaining;
    FILE *file;

    if (socket_fd < 0 || remote_path == NULL || local_path == NULL) {
        fprintf(stderr, "Erreur : argument invalide\n");
        return -1;
    }

    if (!valid_relative_path(remote_path) || send_line(socket_fd, "DOWNLOAD\n") < 0 ||
        send_line(socket_fd, remote_path) < 0 || send_line(socket_fd, "\n") < 0) {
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

int download_file(int socket_fd, const char *remote_path, const char *local_path) {
    char name[TRANSFER_NAME_MAX + 1];

    if (file_name(remote_path, name, sizeof(name)) != 0) {
        fprintf(stderr, "Erreur : nom de fichier invalide\n");
        return -1;
    }
    return download_file_from(socket_fd, name, local_path);
}

static int join_path(char *result, size_t result_size, const char *parent,
                     const char *name, char separator) {
    size_t parent_length = strlen(parent);
    int length;
    if (parent_length > 0 &&
        (parent[parent_length - 1] == '/' ||
         parent[parent_length - 1] == '\\')) {
        length = snprintf(result, result_size, "%s%s", parent, name);
    } else {
        length = snprintf(result, result_size, "%s%c%s", parent, separator,
                          name);
    }
    return length < 0 || (size_t)length >= result_size ? -1 : 0;
}

static int make_remote_directory(int socket_fd, const char *path) {
    char reply[64];

    if (!valid_relative_path(path) || send_line(socket_fd, "MKDIR\n") < 0 ||
        send_line(socket_fd, path) < 0 || send_line(socket_fd, "\n") < 0 ||
        recv_line(socket_fd, reply, sizeof(reply)) < 0 || strcmp(reply, "DONE") != 0) {
        fprintf(stderr, "Erreur : creation du dossier distant impossible : %s\n", path);
        return -1;
    }
    return 0;
}

static int make_local_directory(const char *path) {
    struct stat info;

    if (lstat(path, &info) == 0) {
        if (S_ISDIR(info.st_mode) && !S_ISLNK(info.st_mode)) {
            return 0;
        }
        fprintf(stderr, "Erreur : le chemin local n'est pas un dossier : %s\n", path);
        return -1;
    }
    if (errno != ENOENT || mkdir(path, 0755) != 0) {
        fprintf(stderr, "Erreur : creation du dossier local impossible : %s\n", path);
        return -1;
    }
    return 0;
}

static int upload_tree(int socket_fd, const char *local_path,
                       const char *remote_path) {
    struct stat info;

    if (lstat(local_path, &info) != 0 || S_ISLNK(info.st_mode)) {
        fprintf(stderr, "Erreur : chemin local inaccessible ou lien symbolique : %s\n",
                local_path);
        return -1;
    }
    if (S_ISREG(info.st_mode)) {
        return upload_file_to(socket_fd, local_path, remote_path);
    }
    if (!S_ISDIR(info.st_mode) ||
        make_remote_directory(socket_fd, remote_path) != 0) {
        fprintf(stderr, "Erreur : type de fichier non pris en charge : %s\n",
                local_path);
        return -1;
    }

    {
        DIR *dir = opendir(local_path);
        struct dirent *entry;
        int result = 0;

        if (dir == NULL) {
            fprintf(stderr, "Erreur : ouverture du dossier impossible : %s\n",
                    local_path);
            return -1;
        }
        errno = 0;
        while ((entry = readdir(dir)) != NULL) {
            char local_child[TRANSFER_PATH_MAX];
            char remote_child[TRANSFER_PATH_MAX];
#ifdef _WIN32
            const char local_separator = '\\';
#else
            const char local_separator = '/';
#endif
            if (strcmp(entry->d_name, ".") == 0 ||
                strcmp(entry->d_name, "..") == 0) {
                continue;
            }
            if (!valid_file_name(entry->d_name) ||
                join_path(local_child, sizeof(local_child), local_path,
                          entry->d_name, local_separator) != 0 ||
                join_path(remote_child, sizeof(remote_child), remote_path,
                          entry->d_name, '/') != 0 ||
                upload_tree(socket_fd, local_child, remote_child) != 0) {
                result = -1;
                break;
            }
            errno = 0;
        }
        if (entry == NULL && errno != 0) {
            fprintf(stderr, "Erreur : lecture du dossier impossible : %s\n",
                    local_path);
            result = -1;
        }
        if (closedir(dir) != 0) {
            fprintf(stderr, "Erreur : fermeture du dossier impossible : %s\n",
                    local_path);
            result = -1;
        }
        return result;
    }
}

static void free_remote_entries(struct remote_entry *entries) {
    while (entries != NULL) {
        struct remote_entry *next = entries->next;
        free(entries);
        entries = next;
    }
}

static int download_tree(int socket_fd, const char *remote_path,
                         const char *local_path) {
    char reply[TRANSFER_NAME_MAX + 4];
    struct remote_entry *entries = NULL;
    struct remote_entry **tail = &entries;

    if (!valid_relative_path(remote_path) ||
        send_line(socket_fd, "LIST\n") < 0 ||
        send_line(socket_fd, remote_path) < 0 || send_line(socket_fd, "\n") < 0 ||
        recv_line(socket_fd, reply, sizeof(reply)) < 0) {
        fprintf(stderr, "Erreur : listage distant impossible : %s\n", remote_path);
        return -1;
    }
    if (strcmp(reply, "FILE") == 0) {
        return download_file_from(socket_fd, remote_path, local_path);
    }
    if (strcmp(reply, "DIR") != 0) {
        fprintf(stderr, "Erreur : dossier distant introuvable : %s\n", remote_path);
        return -1;
    }
    if (make_local_directory(local_path) != 0) {
        return -1;
    }

    for (;;) {
        struct remote_entry *entry;
        size_t name_length;

        if (recv_line(socket_fd, reply, sizeof(reply)) < 0) {
            free_remote_entries(entries);
            fprintf(stderr, "Erreur : listage distant interrompu : %s\n", remote_path);
            return -1;
        }
        if (strcmp(reply, "ERR") == 0) {
            free_remote_entries(entries);
            fprintf(stderr, "Erreur : lecture du dossier distant impossible : %s\n",
                    remote_path);
            return -1;
        }
        if (strcmp(reply, "DONE") == 0) {
            break;
        }
        if ((reply[0] != 'D' && reply[0] != 'F') || reply[1] != ' ') {
            free_remote_entries(entries);
            fprintf(stderr, "Erreur : reponse de listage invalide\n");
            return -1;
        }
        name_length = strlen(reply + 2);
        if (name_length > TRANSFER_NAME_MAX || !valid_file_name(reply + 2)) {
            free_remote_entries(entries);
            fprintf(stderr, "Erreur : nom distant invalide\n");
            return -1;
        }
        entry = malloc(sizeof(*entry));
        if (entry == NULL) {
            free_remote_entries(entries);
            fprintf(stderr, "Erreur : memoire insuffisante\n");
            return -1;
        }
        entry->type = reply[0];
        memcpy(entry->name, reply + 2, name_length + 1);
        entry->next = NULL;
        *tail = entry;
        tail = &entry->next;
    }

    while (entries != NULL) {
        struct remote_entry *entry = entries;
        char remote_child[TRANSFER_PATH_MAX];
        char local_child[TRANSFER_PATH_MAX];
        int result;
#ifdef _WIN32
        const char local_separator = '\\';
#else
        const char local_separator = '/';
#endif

        entries = entry->next;
        if (join_path(remote_child, sizeof(remote_child), remote_path,
                      entry->name, '/') != 0 ||
            join_path(local_child, sizeof(local_child), local_path,
                      entry->name, local_separator) != 0) {
            result = -1;
        } else if (entry->type == 'D') {
            result = download_tree(socket_fd, remote_child, local_child);
        } else {
            result = download_file_from(socket_fd, remote_child, local_child);
        }
        free(entry);
        if (result != 0) {
            free_remote_entries(entries);
            return -1;
        }
    }
    return 0;
}

int transfer_path(int socket_fd, transfer_action_t action,
                  const char *source, const char *destination) {
    char name[TRANSFER_NAME_MAX + 1];

    if (socket_fd < 0 || source == NULL || source[0] == '\0') {
        fprintf(stderr, "Erreur : chemin source invalide\n");
        return -1;
    }
    switch (action) {
        case TRANSFER_UPLOAD:
            if (file_name(source, name, sizeof(name)) != 0) {
                fprintf(stderr, "Erreur : nom de dossier invalide\n");
                return -1;
            }
            return upload_tree(socket_fd, source, name);
        case TRANSFER_DOWNLOAD:
            if (destination == NULL || destination[0] == '\0' ||
                file_name(source, name, sizeof(name)) != 0) {
                fprintf(stderr, "Erreur : chemin de destination invalide\n");
                return -1;
            }
            return download_tree(socket_fd, name, destination);
        case TRANSFER_REMOVE:
            return remove_remote(socket_fd, source);
        default:
            fprintf(stderr, "Erreur : action de transfert inconnue\n");
            return -1;
    }
}

int remove_remote(int socket_fd, const char *name) {
    char reply[64];

    if (socket_fd < 0 || !valid_relative_path(name)) {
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
    char name[TRANSFER_PATH_MAX];
    char size_line[64];
    char path[TRANSFER_PATH_MAX];
    unsigned long long remaining;
    FILE *file;

    if (recv_line(socket_fd, name, sizeof(name)) < 0 ||
        !valid_relative_path(name) ||
        make_server_path(path, sizeof(path), root, name) != 0) {
        send_line(socket_fd, "ERR\n");
        fprintf(stderr, "Erreur : chemin de fichier invalide\n");
        return -1;
    }

    if (strcmp(command, "MKDIR") == 0) {
        struct stat info;

        if (lstat(path, &info) == 0) {
            if (S_ISDIR(info.st_mode) && !S_ISLNK(info.st_mode)) {
                return send_line(socket_fd, "DONE\n");
            }
            send_line(socket_fd, "ERR\n");
            fprintf(stderr, "Erreur : le chemin serveur n'est pas un dossier : %s\n",
                    name);
            return 0;
        }
        if (errno != ENOENT || mkdir(path, 0755) != 0) {
            send_line(socket_fd, "ERR\n");
            fprintf(stderr, "Erreur : creation du dossier serveur impossible : %s\n",
                    name);
            return 0;
        }
        return send_line(socket_fd, "DONE\n");
    }

    if (strcmp(command, "LIST") == 0) {
        struct stat info;

        if (lstat(path, &info) != 0 ||
            (!S_ISDIR(info.st_mode) && !S_ISREG(info.st_mode)) ||
            S_ISLNK(info.st_mode)) {
            return send_line(socket_fd, "ERR\n");
        }
        if (S_ISREG(info.st_mode)) {
            return send_line(socket_fd, "FILE\n");
        }
        {
            DIR *dir = opendir(path);
            struct dirent *entry;

            if (dir == NULL || send_line(socket_fd, "DIR\n") < 0) {
                if (dir != NULL) {
                    closedir(dir);
                }
                return -1;
            }
            for (;;) {
                char child[TRANSFER_PATH_MAX];
                char line[TRANSFER_NAME_MAX + 4];
                struct stat child_info;
                int length;

                errno = 0;
                entry = readdir(dir);
                if (entry == NULL) {
                    if (errno != 0) {
                        send_line(socket_fd, "ERR\n");
                        closedir(dir);
                        fprintf(stderr, "Erreur : lecture du dossier serveur impossible : %s\n",
                                name);
                        return -1;
                    }
                    break;
                }
                if (strcmp(entry->d_name, ".") == 0 ||
                    strcmp(entry->d_name, "..") == 0) {
                    continue;
                }
                if (!valid_file_name(entry->d_name)) {
                    send_line(socket_fd, "ERR\n");
                    closedir(dir);
                    fprintf(stderr, "Erreur : nom distant non pris en charge\n");
                    return -1;
                }
                length = snprintf(child, sizeof(child), "%s/%s", path,
                                  entry->d_name);
                if (length < 0 || (size_t)length >= sizeof(child) ||
                    lstat(child, &child_info) != 0) {
                    send_line(socket_fd, "ERR\n");
                    closedir(dir);
                    fprintf(stderr, "Erreur : acces a un element distant impossible : %s\n",
                            entry->d_name);
                    return -1;
                }
                if ((!S_ISDIR(child_info.st_mode) &&
                     !S_ISREG(child_info.st_mode)) ||
                    S_ISLNK(child_info.st_mode)) {
                    send_line(socket_fd, "ERR\n");
                    closedir(dir);
                    fprintf(stderr, "Erreur : type de fichier distant non pris en charge : %s\n",
                            entry->d_name);
                    return -1;
                }
                length = snprintf(line, sizeof(line), "%c %s\n",
                                  S_ISDIR(child_info.st_mode) ? 'D' : 'F',
                                  entry->d_name);
                if (length < 0 || (size_t)length >= sizeof(line) ||
                    send_all(socket_fd, line, (size_t)length) < 0) {
                    closedir(dir);
                    return -1;
                }
            }
            if (closedir(dir) != 0) {
                return -1;
            }
        }
        return send_line(socket_fd, "DONE\n");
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
        struct stat info;

        if (recv_line(socket_fd, size_line, sizeof(size_line)) < 0 ||
            read_transfer_size(size_line, &remaining) != 0) {
            send_line(socket_fd, "ERR\n");
            fprintf(stderr, "Erreur : taille de fichier invalide\n");
            return -1;
        }

        if (lstat(path, &info) == 0) {
            if (!S_ISREG(info.st_mode) || S_ISLNK(info.st_mode)) {
                send_line(socket_fd, "ERR\n");
                fprintf(stderr, "Erreur : le chemin distant n'est pas un fichier : %s\n",
                        name);
                return 0;
            }
        } else if (errno != ENOENT) {
            send_line(socket_fd, "ERR\n");
            fprintf(stderr, "Erreur : acces au fichier serveur impossible : %s\n",
                    name);
            return 0;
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
        struct stat info;

        if (lstat(path, &info) != 0 || S_ISLNK(info.st_mode) ||
            get_file_size(path, &size) != 0) {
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
