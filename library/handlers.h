#include "protocol.h"
#include "network.h"

int client_authenticate(int sock_fd, const char *password);

int server_authenticate(int client_fd, const char *password);

void handle_client(int client_fd, const char *password);