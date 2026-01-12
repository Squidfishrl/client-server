#include "arg_parser.h"
#include "../shared/protocol.h"

#include <err.h>
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <getopt.h>
#include <string.h>

void print_help(const char *program_name) {
        printf("Usage: %s [OPTIONS]\n", program_name);
        printf("Options:\n");
        printf("  -p, --port=NUMBER            Port to listen on (default: %d)\n", DEFAULT_PORT);
        printf("  -l, --listen_ip=NUMBER       IPv4 address the server listens on (default: %s)\n", DEFAULT_LISTEN_IP);
        printf("  -h, --help                   Print this message\n");
}

void parse_args(int argc, char *argv[], struct config_t *config) {
        const char *short_options = "p:l:h";

        static struct option long_options[] = {
                {"port",      required_argument, NULL, 'p'},
                {"listen_ip", required_argument, NULL, 'l'},
                {"help",      no_argument,       NULL, 'h'},
                {NULL,        0,                 NULL,  0}
        };

        int option_index = 0;
        int c;

        while (-1 != (c = getopt_long(argc,
                                      argv,
                                      short_options,
                                      long_options,
                                      &option_index))
        ) {
                switch (c) {
                case 'p':  // --port
                        errno = 0;
                        char *endptr;
                        long port = strtol(optarg, &endptr, 10);

                        if (0 != errno)
                                err(EXIT_FAILURE, "strtol");

                        if (*endptr != '\0' || port <= 0 || port > 65535) {
                                errno = EINVAL;
                                fprintf(stderr, "Port is not a number between 1-65535\n");
                                err(EXIT_FAILURE, "strtol");
                        }

                        config->port = (int)port;
                        break;
                case 'l':  // --listen_ip
                        if (0 == strlen(optarg)) {
                                errno = EINVAL;
                                fprintf(stderr, "Empty IPv4 address\n");
                                err(EXIT_FAILURE, NULL);
                        }

                        config->server_listen_ip = optarg;
                        break;
                case 'h':
                        config->help_flag = true;
                        break;
                case '?':
                        fprintf(stderr, "Invalid option. See %s --help\n", argv[0]);
                        exit(EXIT_FAILURE);
                default:
                        fprintf(stderr, "Unexpected parsing error\n");
                        exit(EXIT_FAILURE);
                }
        }
}
