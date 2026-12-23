#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../library/handlers.h"
#include "../library/network.h"
#include "../library/protocol.h"
#include "../library/transfer.h"

int client_authenticate(int sock_fd, const char *password) {
    char reply[64];
    ssize_t n;
    size_t pw_len;

    if (sock_fd < 0 || password == NULL || password[0] == '\0') {
        fprintf(stderr, "Authentification refusee : mot de passe manquant\n");
        return -1;
    }

    pw_len = strlen(password);
    if (pw_len + 1 >= AUTH_MAX_LEN) {
        fprintf(stderr, "Authentification refusee : mot de passe trop long\n");
        return -1;
    }

    if (send_all(sock_fd, password, pw_len) < 0 || send_all(sock_fd, "\n", 1) < 0) {
        perror("send");
        return -1;
    }

    n = recv_line(sock_fd, reply, sizeof(reply));
    if (n < 0) {
        fprintf(stderr, "Connexion refusee ou interrompue par le serveur\n");
        return -1;
    }

    if (strcmp(reply, "AUTH_OK") != 0) {
        fprintf(stderr, "Acces refuse : mot de passe incorrect\n");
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
        fprintf(stderr, "Authentification refusee : mot de passe invalide\n");
        return -1;
    }

    if (send_all(client_fd, AUTH_OK_MSG, strlen(AUTH_OK_MSG)) < 0) {
        return -1;
    }

    printf("Un client s'est connecte !\n");
    return 0;
}

void handle_client(int client_fd, const char *password, const char *root) {
    char buf[BUF_SIZE];
    ssize_t n;

    if (server_authenticate(client_fd, password) < 0) {
        return;
    }

    while ((n = recv_line(client_fd, buf, sizeof(buf))) == 0) {
        if (strcmp(buf, "UPLOAD") == 0 || strcmp(buf, "DOWNLOAD") == 0 ||
            strcmp(buf, "REMOVE") == 0 || strcmp(buf, "MKDIR") == 0 ||
            strcmp(buf, "LIST") == 0) {
            if (handle_file_transfer(client_fd, buf, root) != 0) {
                return;
            }
            continue;
        }
        printf("Recu : %s\n", buf);
        fflush(stdout);
    }
}
