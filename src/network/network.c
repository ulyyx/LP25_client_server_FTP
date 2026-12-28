#include <errno.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../library/network.h"


static volatile sig_atomic_t stop_requested = 0;

static void handle_stop_signal(int sig) {
    (void)sig;
    stop_requested = 1;
}

int network_install_sigint_handler(void) {
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_stop_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* pas de SA_RESTART : accept() et recv() sont interrompus */

    if (sigaction(SIGINT, &sa, NULL) < 0 || sigaction(SIGTERM, &sa, NULL) < 0) {
        return -1;
    }
    return 0;
}

int network_stop_requested(void) {
    return stop_requested;
}


int network_connect_to_server(const char *host, const char *port) {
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

int network_create_listener(const char *port) {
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

int network_accept_client(int server_fd) {
    int client_fd;

    do {
        client_fd = accept(server_fd, NULL, NULL);
    } while (client_fd < 0 && errno == EINTR && !stop_requested);

    return client_fd;
}

int network_close_socket(int fd) {
    return close(fd);
}

int network_ignore_sigpipe(void) {
    return signal(SIGPIPE, SIG_IGN) == SIG_ERR ? -1 : 0;
}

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

int recv_all(int fd, void *buf, size_t len) {
    char *ptr = buf;
    size_t received = 0;

    while (received < len) {
        ssize_t n = recv(fd, ptr + received, len - received, 0);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return -1;
        }
        received += (size_t)n;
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
            if (stop_requested) {
                return -1;
            }
            continue;
        }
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
