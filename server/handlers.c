#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../library/protocol.h"

int send_all(int fd, const void *buf, size_t len) {
    const char *ptr = buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, ptr + sent, len - sent, 0);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

int recv_line(int fd, char *buf, size_t max_len) {
    size_t idx = 0;

    if (fd < 0 || buf == NULL || max_len < 2) {
        return -1;
    }

    while (idx < max_len - 1) {
        char c;
        ssize_t n = recv(fd, &c, 1, 0);

        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return -1;
        }
        if (c == '\n') {
            break;
        }
        buf[idx++] = c;
    }

    buf[idx] = '\0';
    return 0;
}

int client_authenticate(int sock_fd, const char *password) {
    char reply[64];
    ssize_t n;
    size_t pw_len;

    if (sock_fd < 0 || password == NULL || password[0] == '\0') {
        fprintf(stderr, "Authentification refusee : mot de passe manquant.\n");
        return -1;
    }

    pw_len = strlen(password);
    if (pw_len + 1 >= AUTH_MAX_LEN) {
        fprintf(stderr, "Authentification refusee : mot de passe trop long.\n");
        return -1;
    }

    if (send_all(sock_fd, password, pw_len) < 0 || send_all(sock_fd, "\n", 1) < 0) {
        perror("send");
        return -1;
    }

    n = recv(sock_fd, reply, sizeof(reply) - 1, 0);
    if (n <= 0) {
        fprintf(stderr, "Connexion refusee ou interrompue par le serveur.\n");
        return -1;
    }
    reply[n] = '\0';

    if (strcmp(reply, AUTH_OK_MSG) != 0) {
        fprintf(stderr, "Acces refuse : mot de passe incorrect.\n");
        return -1;
    }

    return 0;
}

int server_authenticate(int client_fd, const char *password) {
    char received_pw[AUTH_MAX_LEN];

    if (client_fd < 0 || password == NULL || password[0] == '\0') {
        return -1;
    }

    if (recv_line(client_fd, received_pw, sizeof(received_pw)) < 0) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        return -1;
    }

    if (strcmp(received_pw, password) != 0) {
        send_all(client_fd, AUTH_ERR_MSG, strlen(AUTH_ERR_MSG));
        fprintf(stderr, "Authentification refusee : mot de passe invalide.\n");
        return -1;
    }

    if (send_all(client_fd, AUTH_OK_MSG, strlen(AUTH_OK_MSG)) < 0) {
        return -1;
    }

    printf("Un client s'est connecte !\n");
    return 0;
}

void handle_client(int client_fd, const char *password) {
    char buf[BUF_SIZE];
    ssize_t n;

    if (server_authenticate(client_fd, password) < 0) {
        return;
    }

    while ((n = recv(client_fd, buf, sizeof(buf) - 1, 0)) > 0) {
        buf[n] = '\0';
        printf("Recu : %s\n", buf);
        fflush(stdout);
    }
    if (n < 0) {
        perror("recv");
    }
}
