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


        char buf[128] = {0};

        //while (1) {
        //        int size = read(STDIN_FILENO, buf, 127);
        //        ssize_t bytes_sent = protocol_send_message(
        //                server.fd,
        //                PROT_HANDSHAKE_REQUEST,
        //                size,
        //                buf);

        //        if (-1 == bytes_sent) {
        //                break;
        //        }

        //        if (-2 == bytes_sent) {
        //                perror("protocol_send_message");
        //                break;
        //        }
        //}

        read(0, buf, 10);

        struct sorting_meta_t meta = {
                .array_type = ARR_TYPE_INT32,
                .worker_threads = 2,
                .ascending = true,
                .array_size = 100,
        };

        if (-1 == protocol_send_sort_request(server.fd, &meta))
                err(EXIT_FAILURE, "protocol_send_sort_request");

        struct protocol_header_t response_header;
        char *payload = protocol_receive_message(server.fd, &response_header);

        if (NULL == payload) {
                warn("protocol_receive_message");
        }

        if (response_header.type == MSG_TYPE_REFUSE_SORTING) {
                printf("Sorting refused\n");
        } else if (response_header.type == MSG_TYPE_ACCEPT_SORTING) {
                printf("Sorting accepted\n");
        }

        free(payload);
        payload = NULL;

        printf ("press enter to continue\n");
        read(0, buf, 10);

        int32_t unsorted_arr[7] = {7, 3, 2 ,8, 1, 5, 2};
        struct sorting_meta_t arr_meta = {
                .array_type = ARR_TYPE_INT32,
                .array_size = 7,
                .ascending = true,
                .worker_threads = 2,
        };

        struct unsorted_arr_t sort_payload = {
                .arr = unsorted_arr,
                .meta = &arr_meta,
        };

        if (-1 == protocol_send_arr_data(server.fd, &sort_payload)) {
                err(EXIT_FAILURE, "protocol_send_arr_data");
        }


        payload = protocol_receive_message(server.fd, &response_header);

        if (NULL == payload) {
                warn("protocol_receive_message");
        }

        if (response_header.type == MSG_TYPE_REFUSE_SORTING) {
                printf("Sorting refused\n");
        } else if (response_header.type == MSG_TYPE_SORTED_ARRAY_DATA) {
                printf("Sorting completed\n");

                struct sorted_arr_t *sorted_arr_data = (struct sorted_arr_t *) payload;
                int32_t *arr = (void *) (payload + sizeof(struct sorting_meta_t) + sizeof(struct sort_time_t));

                //printf("%p and %p\n", (void *)arr, sorted_arr_data->arr);

                printf("CPU time: %f\nPerceived time: %f\n",
                       sorted_arr_data->time.cpu_time,
                       sorted_arr_data->time.perceived_time);

                for (int i = 0; i < sorted_arr_data->meta.array_size; ++i) {
                        printf("%d ", arr[i]);
                }

                printf("\n");
        }

        free(payload);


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
