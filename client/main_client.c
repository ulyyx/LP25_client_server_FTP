#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

static int valid_port(const char *port)
{
    char *end = NULL;
    unsigned long value;

    errno = 0;
    value = strtoul(port, &end, 10);
    return errno == 0 && end != port && *end == '\0' &&
           value >= 1 && value <= 65535;
}

static int connect_to_server(const char *host, const char *port)
{
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    int socket_fd = -1;
    int result;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    result = getaddrinfo(host, port, &hints, &addresses);
    if (result != 0) {
        fprintf(stderr, "Impossible de résoudre %s : %s\n",
                host, gai_strerror(result));
        return -1;
    }

    for (address = addresses; address != NULL; address = address->ai_next) {
        socket_fd = socket(address->ai_family, address->ai_socktype,
                           address->ai_protocol);
        if (socket_fd == -1) {
            continue;
        }
        if (connect(socket_fd, address->ai_addr, address->ai_addrlen) == 0) {
            break;
        }
        close(socket_fd);
        socket_fd = -1;
    }

    freeaddrinfo(addresses);
    if (socket_fd == -1) {
        perror("Connexion au serveur");
    }
    return socket_fd;
}

int main(int argc, char **argv)
{
    int socket_fd;
    size_t message_length;
    size_t sent = 0;

    if (argc != 4) {
        fprintf(stderr, "Usage : %s <hôte> <port> <message>\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (!valid_port(argv[2])) {
        fprintf(stderr, "Port invalide : %s (attendu : 1-65535)\n", argv[2]);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);
    socket_fd = connect_to_server(argv[1], argv[2]);
    if (socket_fd == -1) {
        return EXIT_FAILURE;
    }

    message_length = strlen(argv[3]);
    while (sent < message_length) {
        ssize_t result = send(socket_fd, argv[3] + sent,
                              message_length - sent, 0);
        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result <= 0) {
            if (result < 0) {
                perror("Envoi du message");
            } else {
                fprintf(stderr, "La connexion a été interrompue pendant l'envoi.\n");
            }
            close(socket_fd);
            return EXIT_FAILURE;
        }
        sent += (size_t)result;
    }

    if (close(socket_fd) < 0) {
        perror("Fermeture de la connexion");
        return EXIT_FAILURE;
    }

    puts("Message envoyé.");
    return EXIT_SUCCESS;
}