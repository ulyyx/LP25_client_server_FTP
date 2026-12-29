#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <getopt.h>
#include "../library/server.h"
#include "../library/handlers.h"
#include "../library/protocol.h"
#include "../library/network.h"

#ifndef UNIT_TEST_OPTS
int main(int argc, char **argv) {
    server_options_t opts;
    const char *port;
    int server_fd;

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

        if (network_install_sigint_handler() < 0) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    server_fd = network_create_listener(port);

    if (server_fd < 0) {
        return EXIT_FAILURE;
    }

    printf("Ecoute sur le port %s...\n", port);
    
        while (!network_stop_requested()) {
        int client_fd = network_accept_client(server_fd);
        if (client_fd < 0) {
            if (!network_stop_requested()) {
                perror("accept");
            }
            break;
        }
        handle_client(client_fd, opts.password, opts.root);
        network_close_socket(client_fd);
    }

    printf("\nArret du serveur.\n");

    network_close_socket(server_fd);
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

    if (optind != argc) {
        fprintf(stderr, "Erreur: argument positionnel inattendu: %s\n", argv[optind]);
        return -1;
    }

    if (opts->password == NULL || opts->password[0] == '\0') {
        fprintf(stderr, "Erreur: le mot de passe (-p / --password) est obligatoire\n");
        return -1;
    }

    return 0;
}