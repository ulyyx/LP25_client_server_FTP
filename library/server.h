#ifndef SERVER_H
#define SERVER_H

#define SERVER_DEFAULT_PORT "2121"
#define SERVER_DEFAULT_ROOT "./ftp_root"

typedef struct {
    const char *port;
    const char *password;
    const char *root;
    int multi;
    int help;
} server_options_t;

void print_server_help(const char *prog_name);

int parse_server_options(int argc, char *argv[], server_options_t *opts);

#endif