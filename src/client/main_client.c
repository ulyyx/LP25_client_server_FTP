#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../library/client.h"
#include "../library/handlers.h"
#include "../library/protocol.h"
#include "../library/network.h"
#include "../library/ui.h"

void print_client_help(const char *prog_name) {
    printf("Usage: %s [options]\n", prog_name);
    printf("Options:\n");
    printf("  -h, --help         Affiche cette aide\n");
    printf("  -s, --server HOST  Adresse IP ou nom du serveur\n");
    printf("  -P, --port PORT    Port TCP (defaut: %s)\n", CLIENT_DEFAULT_PORT);
    printf("  -p, --password PW  Mot de passe de connexion\n");
    printf("  -T, --test         Envoie le message de test \"test\" au serveur\n");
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

    if (opts->action == ACTION_NONE && !opts->test) {
        opts->interactive = 1;
    }

    if (opts->server == NULL || opts->server[0] == '\0') {
        fprintf(stderr, "Erreur: l'option --server (-s) est obligatoire.\n");
        return -1;
    }

    if (!opts->interactive && !opts->test && (opts->source == NULL || opts->source[0] == '\0')) {
        fprintf(stderr, "Erreur: l'option --source (-f) est requise pour cette action.\n");
        return -1;
    }

    return 0;
}

#ifndef UNIT_TEST_OPTS
int main(int argc, char *argv[]) {
    client_options_t opts;
    ui_context_t ui;
    int fd;
    int exit_code = EXIT_SUCCESS;

    if (parse_client_options(argc, argv, &opts) < 0) {
        print_client_help(argv[0]);
        return EXIT_FAILURE;
    }
    if (opts.help) {
        print_client_help(argv[0]);
        return EXIT_SUCCESS;
    }

    if (network_ignore_sigpipe() < 0) {
        perror("signal");
        return EXIT_FAILURE;
    }

    fd = network_connect_to_server(opts.server, opts.port);
    if (fd < 0) {
        return EXIT_FAILURE;
    }

    if (client_authenticate(fd, opts.password) < 0) {
        network_close_socket(fd);
        return EXIT_FAILURE;
    }

    if (opts.test) {
        printf("Authentification reussie !\n");
        if (send_all(fd, "test\n", 5) < 0) {
            network_close_socket(fd);
            return EXIT_FAILURE;
        }
        network_close_socket(fd);
        puts("Message de test envoye.");
        return EXIT_SUCCESS;
    }

    if (opts.action == ACTION_REMOVE) {
        if (ftp_client_remove(fd, opts.source) != 0) {
            fprintf(stderr, "Erreur lors de la suppression sur le serveur.\n");
            exit_code = EXIT_FAILURE;
        } else {
            printf("Fichier supprime sur le serveur : %s\n", opts.source);
        }
        network_close_socket(fd);
        return exit_code;
    }

    if (ui_init(&ui) < 0) {
        fprintf(stderr, "Erreur d'initialisation ncurses.\n");
        network_close_socket(fd);
        return EXIT_FAILURE;
    }

    if (opts.action == ACTION_UPLOAD) {
        if (ftp_client_upload(fd, opts.source, 0, &ui, ANIM_MODE_RAW) != 0) {
            exit_code = EXIT_FAILURE;
        }
    } else if (opts.action == ACTION_COMPRESS) {
        if (ftp_client_upload(fd, opts.source, 1, &ui, ANIM_MODE_COMPRESSED) != 0) {
            exit_code = EXIT_FAILURE;
        }
    } else if (opts.action == ACTION_DOWNLOAD) {
        if (ftp_client_download(fd, opts.source, ".", &ui) != 0) {
            exit_code = EXIT_FAILURE;
        }
    } else if (opts.interactive) {
        if (ui_run_interactive_menu(&ui, &opts, fd) < 0) {
            exit_code = EXIT_FAILURE;
        }
    }

    ui_cleanup(&ui);
    network_close_socket(fd);
    return exit_code;
}
#endif