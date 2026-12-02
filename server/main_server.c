#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define DEFAULT_PORT "8080"
#define MESSAGE_BUFFER_SIZE 1024

static int valid_port(const char *port)
{
    char *end = NULL;
    unsigned long value;

    errno = 0;
    value = strtoul(port, &end, 10);
    return errno == 0 && end != port && *end == '\0' &&
           value >= 1 && value <= 65535;
}

static int create_listener(const char *port)
{
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    int socket_fd = -1;
    int result;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    result = getaddrinfo(NULL, port, &hints, &addresses);
    if (result != 0) {
        fprintf(stderr, "Impossible de préparer l'écoute : %s\n",
                gai_strerror(result));
        return -1;
    }

    for (address = addresses; address != NULL; address = address->ai_next) {
        int reuse_address = 1;

        socket_fd = socket(address->ai_family, address->ai_socktype,
                           address->ai_protocol);
        if (socket_fd == -1) {
            continue;
        }

        if (setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR,
                       (const char *)&reuse_address,
                       sizeof(reuse_address)) < 0 ||
            bind(socket_fd, address->ai_addr, address->ai_addrlen) == -1 ||
            listen(socket_fd, SOMAXCONN) == -1) {
            close(socket_fd);
            socket_fd = -1;
            continue;
        }
        break;
    }

    freeaddrinfo(addresses);
    if (socket_fd == -1) {
        perror("Création du socket serveur");
    }
    return socket_fd;
}

static void receive_message(int client_fd)
{
    char buffer[MESSAGE_BUFFER_SIZE];
    ssize_t received;

    while ((received = recv(client_fd, buffer, sizeof(buffer), 0)) > 0) {
        if (fwrite(buffer, 1, (size_t)received, stdout) != (size_t)received) {
            perror("Affichage du message");
            break;
        }
    }
    if (received < 0) {
        perror("Réception du message");
    }
    putchar('\n');
    fflush(stdout);
}

int main(int argc, char **argv)
{
    const char *port = DEFAULT_PORT;
    int server_fd;

    if (argc > 2) {
        fprintf(stderr, "Usage : %s [port]\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (argc == 2) {
        port = argv[1];
    }
    if (!valid_port(port)) {
        fprintf(stderr, "Port invalide : %s (attendu : 1-65535)\n", port);
        return EXIT_FAILURE;
    }

    server_fd = create_listener(port);
    if (server_fd == -1) {
        return EXIT_FAILURE;
    }

    printf("Serveur en écoute sur le port %s...\n", port);
    fflush(stdout);

    for (;;) {
        int client_fd = accept(server_fd, NULL, NULL);

        if (client_fd == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("Acceptation de la connexion");
            close(server_fd);
            return EXIT_FAILURE;
        }

        fputs("Message reçu : ", stdout);
        fflush(stdout);
        receive_message(client_fd);
        if (close(client_fd) < 0) {
            perror("Fermeture de la connexion client");
        }
    }
}