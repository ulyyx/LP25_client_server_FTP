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

int client_authenticate(int sock_fd, const char *password) {
    char reply[64];
    size_t pw_len;

    if (sock_fd < 0 || !password || password[0] == '\0') return -1;
    pw_len = strlen(password);
    if (pw_len + 1 >= AUTH_MAX_LEN) return -1;

    if (send_all(sock_fd, password, pw_len) < 0 || send_all(sock_fd, "\n", 1) < 0) return -1;
    if (recv_line(sock_fd, reply, sizeof(reply)) < 0) return -1;
    return (strcmp(reply, "AUTH_OK") == 0) ? 0 : -1;
}

int server_authenticate(int client_fd, const char *password) {
    char pw[AUTH_MAX_LEN];
    if (client_fd < 0 || !password || password[0] == '\0') return -1;

    if (recv_line(client_fd, pw, sizeof(pw)) < 0 || strcmp(pw, password) != 0) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        return -1;
    }
    if (send_all(client_fd, AUTH_OK_MSG, strlen(AUTH_OK_MSG)) < 0) return -1;
    printf("Un client s'est connecte !\n");
    fflush(stdout);
    return 0;
}

void ftp_client_free_list(char **entries, size_t count) {
    size_t i;
    if (!entries) return;
    for (i = 0; i < count; ++i) free(entries[i]);
    free(entries);
}

int ftp_client_list(int sock_fd, char ***entries, size_t *count) {
    char line[BUF_SIZE];
    size_t n_items = 0, i;
    char **list = NULL;

    if (sock_fd < 0 || !entries || !count) return -1;
    *entries = NULL;
    *count = 0;

    if (send_all(sock_fd, "LIST\n", 5) < 0 ||
        recv_line(sock_fd, line, sizeof(line)) < 0 ||
        sscanf(line, "LIST_BEGIN %zu", &n_items) != 1) return -1;

    if (n_items > 0) {
        list = calloc(n_items, sizeof(char *));
        if (!list) return -1;
    }

    for (i = 0; i < n_items; ++i) {
        if (recv_line(sock_fd, line, sizeof(line)) < 0) {
            ftp_client_free_list(list, i);
            return -1;
        }
        list[i] = malloc(strlen(line) + 1);
        if (!list[i]) {
            ftp_client_free_list(list, i);
            return -1;
        }
        strcpy(list[i], line);
    }

    if (recv_line(sock_fd, line, sizeof(line)) < 0 || strcmp(line, "LIST_END") != 0) {
        ftp_client_free_list(list, n_items);
        return -1;
    }

    *entries = list;
    *count = n_items;
    return 0;
}

int ftp_client_upload(int sock_fd, const char *local_path, int compressed, ui_context_t *ui, anim_mode_t mode) {
    struct stat st;
    FILE *fp;
    const char *bname;
    char hdr[BUF_SIZE], reply[BUF_SIZE];
    unsigned char buf[CHUNK_SZ];
    size_t sent = 0;
    double t0;
    anim_state_t anim;

    if (sock_fd < 0 || !local_path || local_path[0] == '\0') return -1;
    if (stat(local_path, &st) != 0 || !S_ISREG(st.st_mode)) return -1;

    bname = base_name_of(local_path);
    if (!valid_name(bname)) return -1;

    fp = fopen(local_path, "rb");
    if (!fp) return -1;

    snprintf(hdr, sizeof(hdr), "%s %s %llu\n", compressed ? "COMPRESS" : "UPLOAD", bname, (unsigned long long)st.st_size);
    if (send_all(sock_fd, hdr, strlen(hdr)) < 0) {
        fclose(fp);
        return -1;
    }

    memset(&anim, 0, sizeof(anim));
    anim.mode = mode;
    anim.label = bname;
    anim.total_bytes = (size_t)st.st_size;
    anim.throughput_bps = compressed ? 393216.0 : 131072.0;
    anim.estimated_sec = (double)anim.total_bytes / anim.throughput_bps;

    t0 = now_sec();
    step_ui(ui, &anim, 0, (size_t)st.st_size, t0, 1);

    while (sent < (size_t)st.st_size) {
        size_t want = (size_t)st.st_size - sent;
        size_t n_read;
        if (want > sizeof(buf)) want = sizeof(buf);
        n_read = fread(buf, 1, want, fp);
        if (n_read == 0 || send_all(sock_fd, buf, n_read) < 0) {
            fclose(fp);
            return -1;
        }
        sent += n_read;
        step_ui(ui, &anim, sent, (size_t)st.st_size, t0, 1);
    }

    fclose(fp);
    step_ui(ui, &anim, (size_t)st.st_size, (size_t)st.st_size, t0, compressed ? 6 : 4);

    if (recv_line(sock_fd, reply, sizeof(reply)) < 0) return -1;
    return (strncmp(reply, "UPLOAD_OK", 9) == 0) ? 0 : -1;
}

int ftp_client_download(int sock_fd, const char *remote_name, const char *local_dest_path, ui_context_t *ui) {
    char cmd[BUF_SIZE], reply[BUF_SIZE], out_path[BUF_SIZE];
    unsigned long long file_sz = 0;
    FILE *fp;
    unsigned char buf[CHUNK_SZ];
    size_t recvd = 0;
    double t0;
    anim_state_t anim;

    if (sock_fd < 0 || !valid_name(remote_name)) return -1;

    snprintf(cmd, sizeof(cmd), "DOWNLOAD %s\n", remote_name);
    if (send_all(sock_fd, cmd, strlen(cmd)) < 0 ||
        recv_line(sock_fd, reply, sizeof(reply)) < 0 ||
        sscanf(reply, "FILE_OK %llu", &file_sz) != 1) return -1;

    if (local_dest_path && local_dest_path[0] != '\0') {
        struct stat st;
        if (stat(local_dest_path, &st) == 0 && S_ISDIR(st.st_mode)) {
            snprintf(out_path, sizeof(out_path), "%s/%s", local_dest_path, remote_name);
        } else {
            snprintf(out_path, sizeof(out_path), "%s", local_dest_path);
        }
    } else {
        snprintf(out_path, sizeof(out_path), "./%s", remote_name);
    }

    fp = fopen(out_path, "wb");
    if (!fp) return -1;

    memset(&anim, 0, sizeof(anim));
    anim.mode = ANIM_MODE_COMPRESSED;
    anim.label = remote_name;
    anim.total_bytes = (size_t)file_sz;
    anim.throughput_bps = 262144.0;
    anim.estimated_sec = (double)anim.total_bytes / anim.throughput_bps;

    t0 = now_sec();
    step_ui(ui, &anim, 0, (size_t)file_sz, t0, 1);

    while (recvd < (size_t)file_sz) {
        size_t want = (size_t)file_sz - recvd;
        if (want > sizeof(buf)) want = sizeof(buf);
        if (recv_exact(sock_fd, buf, want) < 0 || fwrite(buf, 1, want, fp) != want) {
            fclose(fp);
            return -1;
        }
        recvd += want;
        step_ui(ui, &anim, recvd, (size_t)file_sz, t0, 1);
    }

    fclose(fp);
    step_ui(ui, &anim, (size_t)file_sz, (size_t)file_sz, t0, 4);
    return 0;
}

int ftp_client_remove(int sock_fd, const char *remote_name) {
    char cmd[BUF_SIZE], reply[BUF_SIZE];
    if (sock_fd < 0 || !valid_name(remote_name)) return -1;

    snprintf(cmd, sizeof(cmd), "REMOVE %s\n", remote_name);
    if (send_all(sock_fd, cmd, strlen(cmd)) < 0 || recv_line(sock_fd, reply, sizeof(reply)) < 0) return -1;
    return (strcmp(reply, "REMOVE_OK") == 0) ? 0 : -1;
}

static void srv_list(int fd, const char *root) {
    DIR *dir = opendir((root && root[0] != '\0') ? root : SERVER_DEFAULT_ROOT);
    struct dirent *ent;
    char **names = NULL;
    size_t count = 0, i;
    char hdr[64];

    if (!dir) {
        send_all(fd, "LIST_BEGIN 0\nLIST_END\n", 22);
        return;
    }

    while ((ent = readdir(dir)) != NULL) {
        char **tmp;
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        tmp = realloc(names, (count + 1) * sizeof(char *));
        if (!tmp) break;
        names = tmp;
        names[count] = malloc(strlen(ent->d_name) + 1);
        if (names[count]) {
            strcpy(names[count], ent->d_name);
            count++;
        }
    }
    closedir(dir);

    snprintf(hdr, sizeof(hdr), "LIST_BEGIN %zu\n", count);
    send_all(fd, hdr, strlen(hdr));
    for (i = 0; i < count; ++i) {
        send_all(fd, names[i], strlen(names[i]));
        send_all(fd, "\n", 1);
        free(names[i]);
    }
    free(names);
    send_all(fd, "LIST_END\n", 9);
}

static void srv_upload(int fd, const char *root, const char *arg) {
    char name[BUF_SIZE], full[BUF_SIZE];
    unsigned long long sz = 0;
    size_t recvd = 0;
    unsigned char buf[CHUNK_SZ];
    FILE *fp;

    if (sscanf(arg, "%255s %llu", name, &sz) != 2 || !valid_name(name) || make_root_path(root, name, full, sizeof(full)) < 0) {
        send_all(fd, "ERR_UPLOAD\n", 11);
        return;
    }
    fp = fopen(full, "wb");
    if (!fp) {
        send_all(fd, "ERR_UPLOAD\n", 11);
        return;
    }

    while (recvd < (size_t)sz) {
        size_t want = (size_t)sz - recvd;
        if (want > sizeof(buf)) want = sizeof(buf);
        if (recv_exact(fd, buf, want) < 0 || fwrite(buf, 1, want, fp) != want) {
            fclose(fp);
            send_all(fd, "ERR_UPLOAD\n", 11);
            return;
        }
        recvd += want;
    }

    fclose(fp);
    send_all(fd, "UPLOAD_OK\n", 10);
}

static void srv_download(int fd, const char *root, const char *name) {
    char full[BUF_SIZE], hdr[128];
    struct stat st;
    FILE *fp;
    unsigned char buf[CHUNK_SZ];
    size_t n_read;

    if (!valid_name(name) || make_root_path(root, name, full, sizeof(full)) < 0 || stat(full, &st) != 0 || !S_ISREG(st.st_mode)) {
        send_all(fd, "ERR_DOWNLOAD\n", 13);
        return;
    }
    fp = fopen(full, "rb");
    if (!fp) {
        send_all(fd, "ERR_DOWNLOAD\n", 13);
        return;
    }

    snprintf(hdr, sizeof(hdr), "FILE_OK %llu\n", (unsigned long long)st.st_size);
    if (send_all(fd, hdr, strlen(hdr)) < 0) {
        fclose(fp);
        return;
    }
    while ((n_read = fread(buf, 1, sizeof(buf), fp)) > 0) {
        if (send_all(fd, buf, n_read) < 0) break;
    }
    fclose(fp);
}

static void srv_remove(int fd, const char *root, const char *name) {
    char full[BUF_SIZE];
    if (!valid_name(name) || make_root_path(root, name, full, sizeof(full)) < 0 || unlink(full) != 0) {
        send_all(fd, "ERR_REMOVE\n", 11);
        return;
    }
    send_all(fd, "REMOVE_OK\n", 10);
}

void handle_client_with_root(int client_fd, const char *password, const char *root) {
    char buf[BUF_SIZE];
    if (server_authenticate(client_fd, password) < 0) return;

    while (recv_line(client_fd, buf, sizeof(buf)) == 0) {
        if (strcmp(buf, "LIST") == 0) srv_list(client_fd, root);
        else if (strncmp(buf, "UPLOAD ", 7) == 0 || strncmp(buf, "COMPRESS ", 9) == 0) {
            srv_upload(client_fd, root, (buf[0] == 'C') ? (buf + 9) : (buf + 7));
        } else if (strncmp(buf, "DOWNLOAD ", 9) == 0) srv_download(client_fd, root, buf + 9);
        else if (strncmp(buf, "REMOVE ", 7) == 0) srv_remove(client_fd, root, buf + 7);
        else {
            printf("Recu : %s\n", buf);
            fflush(stdout);
        }
    }
}

void handle_client(int client_fd, const char *password) {
    handle_client_with_root(client_fd, password, SERVER_DEFAULT_ROOT);
}