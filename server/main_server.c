#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <getopt.h>
#include "../library/server.h"

#define DEFAULT_PORT "2121"
#define BUF_SIZE 1024

static int create_listener(const char *port) {
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *it;
    int fd = -1;
    int opt = 1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    if (getaddrinfo(NULL, port, &hints, &res) != 0) {
        fprintf(stderr, "Erreur port : %s\n", port);
        return -1;
    }

    for (it = res; it != NULL; it = it->ai_next) {
        fd = socket(it->ai_family, it->ai_socktype, it->ai_protocol);
        if (fd < 0) {
            continue;
        }
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        if (bind(fd, it->ai_addr, it->ai_addrlen) == 0 && listen(fd, 16) == 0) {
            break;
        }
        close(fd);
        fd = -1;
    }

    freeaddrinfo(res);
    if (fd < 0) {
        perror("listen");
    }
    return fd;
}

static void handle_client(int client_fd) {
    char buf[BUF_SIZE];
    ssize_t n;

    while ((n = recv(client_fd, buf, sizeof(buf) - 1, 0)) > 0) {
        buf[n] = '\0';
        printf("Recu : %s\n", buf);
        fflush(stdout);
    }
    if (n < 0) {
        perror("recv");
    }
}

#ifndef UNIT_TEST_OPTS
int main(int argc, char **argv) {
    server_options_t opts;
    const char *port;
    int server_fd;

    if (argc > 1 && argv[1][0] == '-') {
        if (parse_server_options(argc, argv, &opts) < 0) {
            print_server_help(argv[0]);
            return EXIT_FAILURE;
        }
        if (opts.help) {
            print_server_help(argv[0]);
            return EXIT_SUCCESS;
        }

        printf("Port=%s Root=%s Multi=%d\n", opts.port, opts.root, opts.multi);
        port = opts.port;
    } else {
        port = (argc == 2) ? argv[1] : DEFAULT_PORT;
    }

    server_fd = create_listener(port);

    if (server_fd < 0) {
        return EXIT_FAILURE;
    }

    printf("Ecoute sur le port %s...\n", port);
    for (;;) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept");
            break;
        }
        handle_client(client_fd);
        close(client_fd);
    }

    close(server_fd);
    return EXIT_SUCCESS;
}
#endif

void print_server_help(const char *prog_name) {
    printf("Usage: %s [options]\n", prog_name);
    printf("Options:\n");
    printf("  -h, --help         Affiche cette aide\n");
    printf("  -P, --port PORT    Port TCP d'ecoute (defaut: %s)\n", SERVER_DEFAULT_PORT);
    printf("  -p, --password PW  Mot de passe exige des clients\n");
    printf("  -r, --root DIR     Repertoire racine servi (defaut: %s)\n", SERVER_DEFAULT_ROOT);
    printf("  -m, --multi        Autorise plusieurs connexions simultanees\n");
}

int parse_server_options(int argc, char *argv[], server_options_t *opts) {
    static struct option long_options[] = {
        {"help", no_argument, 0, 'h'},
        {"port", required_argument, 0, 'P'},
        {"password", required_argument, 0, 'p'},
        {"root", required_argument, 0, 'r'},
        {"multi", no_argument, 0, 'm'},
        {0, 0, 0, 0}
    };
    int opt;

    if (opts == NULL) {
        return -1;
    }

    memset(opts, 0, sizeof(*opts));
    opts->port = SERVER_DEFAULT_PORT;
    opts->root = SERVER_DEFAULT_ROOT;
    opts->multi = 0;

    optind = 1;
    while ((opt = getopt_long(argc, argv, "hP:p:r:m", long_options, NULL)) != -1) {
        switch (opt) {
            case 'h':
                opts->help = 1;
                return 0;
            case 'P':
                opts->port = optarg;
                break;
            case 'p':
                opts->password = optarg;
                break;
            case 'r':
                opts->root = optarg;
                break;
            case 'm':
                opts->multi = 1;
                break;
            default:
                return -1;
        }
    }

    if (opts->password == NULL || opts->password[0] == '\0') {
        fprintf(stderr, "Erreur: le mot de passe (-p / --password) est obligatoire.\n");
        return -1;
    }

    return 0;
}