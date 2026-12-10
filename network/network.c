#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../library/network.h"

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
