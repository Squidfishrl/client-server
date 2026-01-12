#ifndef __ARG_PARSER_H__
#define __ARG_PARSER_H__

#include <stdbool.h>

struct config_t {
        char *server_listen_ip;
        int port;
        bool help_flag;
};

void print_help(const char *program_name);
void parse_args(int argc, char *argv[], struct config_t *config);

#endif //!__ARG_PARSER_H__
