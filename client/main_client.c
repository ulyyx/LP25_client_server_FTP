#include <errno.h>
#include <netdb.h>
#include <getopt.h>
#include "../library/client.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int connect_to_server(const char *host, const char *port) {
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *it;
    int fd = -1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(host, port, &hints, &res) != 0) {
        fprintf(stderr, "Erreur adresse : %s\n", host);
        return -1;
    }

    for (it = res; it != NULL; it = it->ai_next) {
        fd = socket(it->ai_family, it->ai_socktype, it->ai_protocol);
        if (fd < 0) {
            continue;
        }
        if (connect(fd, it->ai_addr, it->ai_addrlen) == 0) {
            break;
        }
        close(fd);
        fd = -1;
    }

    freeaddrinfo(res);
    if (fd < 0) {
        perror("connect");
    }
    return fd;
}

static int send_all(int fd, const void *buf, size_t len) {
    const char *ptr = buf;
    size_t sent = 0;

    while (sent < len) {
        ssize_t n = send(fd, ptr + sent, len - sent, 0);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            perror("send");
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}


void print_client_help(const char *prog_name) {
    printf("Usage: %s [options]\n", prog_name);
    printf("Options:\n");
    printf("  -h, --help         Affiche cette aide\n");
    printf("  -s, --server HOST  Adresse IP ou nom du serveur\n");
    printf("  -P, --port PORT    Port TCP (defaut: %s)\n", CLIENT_DEFAULT_PORT);
    printf("  -p, --password PW  Mot de passe de connexion\n");
    printf("  -T, --test         Envoie le message de test \"test\" au serveur\n"); //option temporaire de développement
    printf("  -f, --source PATH  Fichier ou dossier source / destination\n");
    printf("  -u, --upload       Envoi brut vers le serveur\n");
    printf("  -z, --compress     Envoi compresse par blocs\n");
    printf("  -d, --download     Telecharge depuis le serveur\n");
    printf("  -r, --remove       Supprime sur le serveur\n");
    printf("  -i, --interactive  Lance l'interface ncurses\n");
}

int parse_client_options(int argc, char **argv, client_options_t *opts) {
    static struct option long_options[] = {
        {"help", no_argument, 0, 'h'},
        {"server", required_argument, 0, 's'},
        {"port", required_argument, 0, 'P'},
        {"password", required_argument, 0, 'p'},
        {"test", no_argument, 0, 'T'},
        {"source", required_argument, 0, 'f'},
        {"upload", no_argument, 0, 'u'},
        {"compress", no_argument, 0, 'z'},
        {"download", no_argument, 0, 'd'},
        {"remove", no_argument, 0, 'r'},
        {"interactive", no_argument, 0, 'i'},
        {0, 0, 0, 0}
    };
    int opt;
    int action_count = 0;

    if (opts == NULL) {
        return -1;
    }

    memset(opts, 0, sizeof(*opts));
    opts->port = CLIENT_DEFAULT_PORT;
    opts->action = ACTION_NONE;

    optind = 1;
    while ((opt = getopt_long(argc, argv, "hs:P:p:Tf:uzdri", long_options, NULL)) != -1) {
        switch (opt) {
            case 'h':
                opts->help = 1;
                return 0;
            case 's':
                opts->server = optarg;
                break;
            case 'P':
                opts->port = optarg;
                break;
            case 'p':
                opts->password = optarg;
                break;
            case 'T':
                opts->test = 1;
                break;
            case 'f':
                opts->source = optarg;
                break;
            case 'u':
                opts->action = ACTION_UPLOAD;
                action_count++;
                break;
            case 'z':
                opts->action = ACTION_COMPRESS;
                action_count++;
                break;
            case 'd':
                opts->action = ACTION_DOWNLOAD;
                action_count++;
                break;
            case 'r':
                opts->action = ACTION_REMOVE;
                action_count++;
                break;
            case 'i':
                opts->interactive = 1;
                break;
            default:
                return -1;
        }
    }

    /* Evite de melanger deux actions contradictoires (-u, -z, -d, -r) */
    if (action_count > 1) {
        fprintf(stderr, "Erreur: choisissez une seule action (-u, -z, -d ou -r).\n");
        return -1;
    }

    if (opts->test && opts->action != ACTION_NONE) {
        fprintf(stderr, "Erreur: l'option -T ne peut pas etre combinee avec une action.\n");
        return -1;
    }

    if (optind != argc) {
        fprintf(stderr, "Erreur: argument positionnel inattendu: %s\n", argv[optind]);
        return -1;
    }

    /* Mode interactif par defaut si aucune action n'est specifiee */
    if (opts->action == ACTION_NONE && !opts->test) {
        opts->interactive = 1;
    }

    if (opts->server == NULL || opts->server[0] == '\0') {
        fprintf(stderr, "Erreur: l'option --server (-s) est obligatoire.\n");
        return -1;
    }

    /* Pour une action directe (-u, -z, -d, -r), un chemin source/cible est requis */
    if (!opts->interactive && (opts->source == NULL || opts->source[0] == '\0')) {
        fprintf(stderr, "Erreur: l'option --source (-f) est requise pour cette action.\n");
        return -1;
    }

    return 0;
}

#ifndef UNIT_TEST_OPTS
int main(int argc, char **argv) {
    client_options_t opts;
    int fd;

    if (parse_client_options(argc, argv, &opts) < 0) {
        print_client_help(argv[0]);
        return EXIT_FAILURE;
    }
    if (opts.help) {
        print_client_help(argv[0]);
        return EXIT_SUCCESS;
    }

    if (opts.test) {
        signal(SIGPIPE, SIG_IGN);
        fd = connect_to_server(opts.server, opts.port);
        if (fd < 0) {
            return EXIT_FAILURE;
        }

        if (send_all(fd, "test", 4) < 0) {
            close(fd);
            return EXIT_FAILURE;
        }

        close(fd);
        puts("Message de test envoye.");
        return EXIT_SUCCESS;
    }

    printf("Serveur=%s Port=%s Action=%d Interactif=%d Source=%s\n",
           opts.server, opts.port, opts.action, opts.interactive,
           opts.source ? opts.source : "(aucune)");
    return EXIT_SUCCESS;
}
#endif
