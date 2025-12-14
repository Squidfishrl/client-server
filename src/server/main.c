#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <err.h>
#include <poll.h>
#include <string.h>

#include "../shared/protocol.h"
#include "../shared/lib/th_pool.h"

#include "pollfd_utils.h"
#include "client_arr.h"

#define MAX_WORKER_THREADS 3

struct client_thread_args_t {
        struct conn_t *conn;
        struct protocol_header_t header;
        char *payload;
};


/**
 * @brief Create and configure a socket that is ready to accept connections.
 *
 * @param port Port to listen to.
 * @param listen_ip IPv4 address to listen to. "0.0.0.0" listens to all 
 * addresses.
 * @param max_conns Maximum connections that can be connected at any one time.
 * 
 * @return:
 * On success a valid file descriptor is returned. The caller is responsible
 * for closing the file descriptor.
 *
 * On failiure -1 is returned, errno is set and an error message is printed to
 * stderr. Any open resources are closed.
 */
static int setup_listen_fd(struct sockaddr_in *addr, uint16_t port, const char *listen_ip, int max_backlog_conns);

/**
 * @brief Accept a client connection and write relevant data in %clients.
 * If the server already has the maximum number of allowed connection, the 
 * connection is closed after being accepted. TODO: send a message to clien 
 * explaining that server is full
 *
 * @param clients Array structure containing client information.
 *
 * @return:
 * On success the index where the client data was written in %clients is
 * returned and address data is written.
 *
 * On failiure -2 is returned, errno is set and client_address is zeroed.
 *
 * If server is full, -1 is returned, the connection is accepted and then 
 * closed.
 */
static int accept_conn(int listen_fd, struct poll_data_t *fds);

void *print_msg_data(void *args);


int main(int argc, char *argv[]) {

        struct sockaddr_in listen_addr = {0};
        int listen_fd = setup_listen_fd(&listen_addr, PORT, LISTEN_IP, MAX_BACKLOG_CONNS);

        if (-1 == listen_fd)
                errx(-1, "setup_listen_fd");

        struct poll_data_t fds;
        if (-1 == poll_data_init(&fds, MAX_CONNS+1, POLLIN))
                err(EXIT_FAILURE, "poll_data_init");

        const struct conn_t listen_conn = {.fd = listen_fd, .address = listen_addr};
        if (-1 == poll_data_add_conn(&fds, &listen_conn)) {
                close(listen_fd);
                err(EXIT_FAILURE, "poll_data_add_conn");
        }

        printf("Server is listening on %s:%d\n", LISTEN_IP, PORT);

        struct th_pool_t th_pool;

        if (0 != th_pool_init(&th_pool, MAX_WORKER_THREADS)) {
                close(listen_fd);
                err(EXIT_FAILURE, "th_pool_init");
        }

        while (1) {
                int events_count = poll(fds.pollfd_arr, poll_data_get_size(&fds), -1);  // -1 means no timeout

                if (-1 == events_count) {
                        warn("poll");
                        break;
                }

                // if timeout is set
                if (0 == events_count) {
                        printf("No poll events occured during timeout\n");
                        continue;
                }

                // accept new connection
                if (POLLIN & fds.pollfd_arr[0].revents) {
                        int client_index = accept_conn(listen_fd, &fds);

                        if (-2 == client_index) {
                                warnx("accept_conn");
                        } else if (client_index >= 0) {
                                struct conn_t *client = client_arr_get(fds.conn_arr, client_index);
                                printf("New connection from %s:%d\n",
                                       inet_ntoa(client->address.sin_addr),
                                       ntohs(client->address.sin_port));
                        }

                        --events_count;
                }


                // Check each client for activity
                for (size_t i = 1; i < poll_data_get_size(&fds) && events_count > 0; ++i) {
                        int curr_fd = fds.pollfd_arr[i].fd;
                        int curr_events = fds.pollfd_arr[i].revents;
                        
                        // if the event is not POLLIN, skip
                        if (!(curr_events & POLLIN)) {
                                continue;
                        }

                        --events_count;

                        struct protocol_header_t recv_header;
                        char *buffer = protocol_receive_message(
                                curr_fd,
                                &recv_header
                        );

                        if (NULL == buffer) {
                                if (-1 == poll_data_remove_conn(&fds, curr_fd)) {
                                        warn("poll_data_remove_conn");
                                }

                                --i;
                                continue;
                        }


                        struct client_thread_args_t *args = malloc(sizeof(struct client_thread_args_t));

                        if (NULL == args) {
                                warn("malloc");
                                printf("client data ignored");
                                continue;
                        }

                        args->conn = fds.conn_arr->arr[i];
                        args->header = recv_header;
                        args->payload = buffer;

                        th_pool_add_task(&th_pool, print_msg_data, args);

                }
        }

        th_pool_free(&th_pool); // also closes threads
        poll_data_free(&fds); // also closes fds

        return EXIT_SUCCESS;
}

void *print_msg_data(void *args) {
        struct client_thread_args_t *data = args;

        char ip_str[16] = {0};
        if (inet_ntop(data->conn->address.sin_family,
                      &data->conn->address.sin_addr,
                      ip_str,
                      sizeof(ip_str))) {
                printf("[%s:%d] %.*s\n", ip_str, data->conn->address.sin_port,
                      data->header.length, data->payload);
        } else {
                printf("Cannot print IP address\n%.*s\n", data->header.length, data->payload);
        }

        free(data->payload);
        free(data);

        return NULL;
}

static int setup_listen_fd(struct sockaddr_in *addr, uint16_t port, const char *listen_ip, int max_backlog_conns) {

        int fd = socket(AF_INET, SOCK_STREAM, 0);

        if (-1 == fd) {
                warn("socket");
                return -1;
        }

        int opt = 1;
        // Avoid "Address already in use" errors when restarting the server.
        if (-1 == setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(int))) {
                warn("setsockopt");
                int temp_errno = errno;

                close(fd);

                errno = temp_errno;
                return -1;
        }

        struct sockaddr_in _addr = {0};
        _addr.sin_family = AF_INET;
        _addr.sin_port = htons(port);

        int res = inet_pton(AF_INET, listen_ip, &_addr.sin_addr);

        if (0 >= res) {
                if (0 == res)
                        errno = EINVAL;

                warn("inet_pton");
                int tmp_errno = errno;

                if (-1 == close(fd))
                        warn("close");

                errno = tmp_errno;

                return -1;
        }

        *addr = _addr;

        if (-1 == bind(fd, (struct sockaddr *) addr, sizeof(*addr))) {
                warn("bind");
                int tmp_errno = errno;

                if (-1 == close(fd))
                        warn("close");

                errno = tmp_errno;

                return -1;
        }

        if (-1 == listen(fd, max_backlog_conns)) {
                int tmp_errno = errno;
                warn("bind");

                if (-1 == close(fd))
                        warn("close");

                errno = tmp_errno;

                return -1;
        }

        return fd;
}

static int accept_conn(int listen_fd, struct poll_data_t *fds) {

        if (listen_fd < 0 || NULL == fds) {
                errno = EINVAL;
                return -2;
        }

        struct sockaddr_in addr = {0};
        socklen_t addr_len = sizeof(struct sockaddr_in);

        int client_fd = accept(listen_fd,
                               (struct sockaddr *) &addr,
                               &addr_len);

        if (-1 == client_fd) {
                warn("accept");
                return -2;
        }


        if (poll_data_is_full(fds)) {
                // TODO: send error message
                warnx("Server is full, closing new connection.\n");

                if (-1 == close(client_fd))
                        warn("close");

                return -1;
        }

        const struct conn_t client = {.fd = client_fd, .address = addr};

        int index = poll_data_add_conn(fds, &client);
        if (-1 == index) {
                warn("poll_data_add_conn");
                return -2;
        }

        return index;
}
