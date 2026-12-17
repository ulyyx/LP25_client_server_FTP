#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../library/handlers.h"
#include "../library/network.h"
#include "../library/protocol.h"
#include "../library/server.h"
#include "../library/transfer.h"

#define CHUNK_SZ 4096

void ui_step_transfer(ui_context_t *ctx, const anim_state_t *state) __attribute__((weak));
void ui_step_transfer(ui_context_t *ctx, const anim_state_t *state) {
    (void)ctx;
    (void)state;
}

static double now_sec(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static const char *base_name_of(const char *path) {
    const char *s = (path != NULL) ? strrchr(path, '/') : NULL;
    return (s != NULL && s[1] != '\0') ? (s + 1) : (path ? path : "");
}

static int valid_name(const char *name) {
    if (!name || name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
    if (strchr(name, '/') != NULL || strstr(name, "..") != NULL) return 0;
    return 1;
}

static int make_root_path(const char *root, const char *name, char *out, size_t sz) {
    const char *r = (root && root[0] != '\0') ? root : SERVER_DEFAULT_ROOT;
    int n = snprintf(out, sz, "%s/%s", r, name);
    return (n > 0 && (size_t)n < sz) ? 0 : -1;
}

static int recv_exact(int fd, void *buf, size_t len) {
    unsigned char *p = (unsigned char *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = recv(fd, p + done, len - done, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static void step_ui(ui_context_t *ui, anim_state_t *st, size_t done, size_t total, double t0, int min_frames) {
    double dt = now_sec() - t0;
    double safe_dt = (dt > 0.01) ? dt : 0.01;
    int i;

    st->sent_bytes = done;
    st->total_bytes = (total > 0) ? total : 1;
    st->progress = (double)st->sent_bytes / (double)st->total_bytes;
    if (st->progress > 1.0) st->progress = 1.0;
    st->throughput_bps = (double)st->sent_bytes / safe_dt;
    if (st->throughput_bps < 1024.0) st->throughput_bps = 1024.0;
    st->estimated_sec = (st->sent_bytes < st->total_bytes)
        ? (double)(st->total_bytes - st->sent_bytes) / st->throughput_bps
        : 0.0;

    if (ui != NULL && ui->main_win != NULL) {
        int frames = (min_frames > 0) ? min_frames : 1;
        for (i = 0; i < frames; ++i) {
            ui_step_transfer(ui, st);
        }
    }
}

static int valid_username(const char *username) {
    size_t length;
    size_t i;

    if (username == NULL || username[0] == '\0') {
        return 0;
    }

    length = strlen(username);
    if (length >= USERNAME_MAX_LEN || strcmp(username, ".") == 0 || strcmp(username, "..") == 0) {
        return 0;
    }

    for (i = 0; i < length; i++) {
        unsigned char character = (unsigned char)username[i];
        if (!((character >= 'a' && character <= 'z') ||
              (character >= 'A' && character <= 'Z') ||
              (character >= '0' && character <= '9') ||
              character == '_' || character == '-')) {
            return 0;
        }
    }
    return 1;
}

int client_authenticate(int sock_fd, const char *username, const char *password) {
    ssize_t n;
    char reply[64];
    size_t pw_len;

    if (sock_fd < 0 || !valid_username(username) ||
        password == NULL || password[0] == '\0') {
        fprintf(stderr, "Authentification refusee : nom d'utilisateur ou mot de passe invalide\n");
        return -1;
    }

    pw_len = strlen(password);
    if (pw_len + 1 >= AUTH_MAX_LEN) return -1;

    if (send_all(sock_fd, username, strlen(username)) < 0 ||
        send_all(sock_fd, "\n", 1) < 0 ||
        send_all(sock_fd, password, pw_len) < 0 ||
        send_all(sock_fd, "\n", 1) < 0) {
        perror("send");
        return -1;
    }

    n = recv_line(sock_fd, reply, sizeof(reply));
    if (n < 0) {
        fprintf(stderr, "Connexion refusee ou interrompue par le serveur\n");
        return -1;
    }

    if (strcmp(reply, "AUTH_OK") != 0) {
        fprintf(stderr, "Acces refuse : identifiants invalides ou dossier utilisateur indisponible\n");
        return -1;
    }

    return 0;
}

int server_authenticate(int client_fd, const char *password, const char *root,
                        char *user_root, size_t user_root_size) {
    char username[USERNAME_MAX_LEN + 1];
    char received_pw[AUTH_MAX_LEN];
    struct stat info;
    size_t root_length;
    int path_length;

    if (client_fd < 0 || password == NULL || password[0] == '\0' ||
        root == NULL || root[0] == '\0' || user_root == NULL ||
        user_root_size == 0) {
        return -1;
    }

    if (recv_line(client_fd, username, sizeof(username)) < 0 ||
        !valid_username(username)) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        fprintf(stderr, "Authentification refusee : nom d'utilisateur invalide\n");
        return -1;
    }

    if (recv_line(client_fd, received_pw, sizeof(received_pw)) < 0) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        return -1;
    }

    if (strcmp(received_pw, password) != 0) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        fprintf(stderr, "Authentification refusee : mot de passe invalide\n");
        return -1;
    }

    root_length = strlen(root);
    path_length = snprintf(user_root, user_root_size, "%s%s%s", root,
                           root[root_length - 1] == '/' ? "" : "/", username);
    if (path_length < 0 || (size_t)path_length >= user_root_size) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        fprintf(stderr, "Erreur : chemin du dossier utilisateur trop long\n");
        return -1;
    }
    if (mkdir(user_root, 0700) != 0 && errno != EEXIST) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        perror("creation du dossier utilisateur");
        return -1;
    }
    if (lstat(user_root, &info) != 0 || !S_ISDIR(info.st_mode) ||
        S_ISLNK(info.st_mode)) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        fprintf(stderr, "Erreur : le dossier utilisateur n'est pas un dossier valide\n");
        return -1;
    }

    if (send_all(client_fd, AUTH_OK_MSG, strlen(AUTH_OK_MSG)) < 0) {
        return -1;
    }

    printf("Utilisateur connecte : %s\n", username);
    return 0;
}

void handle_client(int client_fd, const char *password, const char *root) {
    char buf[BUF_SIZE];
    char user_root[4096];
    ssize_t n;

    if (server_authenticate(client_fd, password, root, user_root,
                            sizeof(user_root)) < 0) {
        return;
    }

    while ((n = recv_line(client_fd, buf, sizeof(buf))) == 0) {
        if (strcmp(buf, "UPLOAD") == 0 || strcmp(buf, "DOWNLOAD") == 0 ||
            strcmp(buf, "REMOVE") == 0 || strcmp(buf, "MKDIR") == 0 ||
            strcmp(buf, "LIST") == 0) {
            if (handle_file_transfer(client_fd, buf, user_root) != 0) {
                return;
            }
            continue;
        }
    }
}
