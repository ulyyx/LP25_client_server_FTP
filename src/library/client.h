#ifndef CLIENT_H
#define CLIENT_H
#define CLIENT_MAX_SOURCES 64

#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLIENT_DEFAULT_PORT "2121"

typedef enum {
    ACTION_NONE = 0,
    ACTION_UPLOAD,
    ACTION_COMPRESS,
    ACTION_DOWNLOAD,
    ACTION_REMOVE
} client_action_t;

typedef struct {
    const char *server;
    const char *port;
    const char *password;
    const char *username;
    const char *source;
    client_action_t action;
    int interactive;
    int test;
    int help;
    const char *sources[CLIENT_MAX_SOURCES];
    int source_count;
} client_options_t;

void print_client_help(const char *prog_name);

int parse_client_options(int argc, char **argv, client_options_t *opts);

#endif