#define _DEFAULT_SOURCE

#include <stdbool.h>
#include <stdint.h>
#include <unistd.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <err.h>
#include <arpa/inet.h>
#include <errno.h>

#include "../shared/conn.h"
#include "../shared/protocol.h"
#include "../shared/arg_parser.h"

#include "cli.h"


// returns server socket fd on success, exits on failure, sets errno
// writes warnings to stderr
// the caller is responsible for freeing the returned file descriptor
int connect_to_server(struct sockaddr_in *server_address, const char *ip_address, unsigned short port);

int main(int argc, char *argv[]) {
        struct config_t config = {
                .server_listen_ip = DEFAULT_LISTEN_IP,
                .port = DEFAULT_PORT,
                .help_flag = 0
        };

        parse_args(argc, argv, &config);

        if (true == config.help_flag) {
                print_help(argv[0]);
                return EXIT_SUCCESS;
        }
        struct conn_t server;
        server.fd = connect_to_server(&server.address, config.server_listen_ip, config.port);

        if (-1 == server.fd) {
                err(EXIT_FAILURE, "connect_to_server");
        }

        printf("Connected to server\n");

        start_cli(server.fd);

        if (-1 == close(server.fd)) {
                warn("close");
        }
        

        return EXIT_SUCCESS;
}

int connect_to_server(struct sockaddr_in *server_address, const char *ip_address, unsigned short port) {
        int server_fd = socket(AF_INET, SOCK_STREAM, 0);

        if (-1 == server_fd) {
                warn("socket");
                return -1;
        }

        if (0 == inet_aton(ip_address, &server_address->sin_addr)) {
                if (-1 == close(server_fd))
                        warn("close");

                errno = EINVAL;
                return -1;
        }

        server_address->sin_family = AF_INET;
        server_address->sin_port = htons(port);

        if (-1 == connect(server_fd, (struct sockaddr *)server_address,
                          sizeof(struct sockaddr_in))) {
                warn("connect");
                int tmp_errno = errno;

                if (-1 == close(server_fd))
                        warn("close");

                errno = tmp_errno;

                return -1;
        }


        return server_fd;
}
