#include "pollfd_utils.h"
#include <stdlib.h>
#include <sys/poll.h>

// -1 on error, sets errno. On success, return 0
int poll_data_init(struct poll_data_t *poll_data, size_t max_size, int poll_listen_events) {
        if (NULL == poll_data) {
                errno = EINVAL;
                return -1;
        }

        poll_data->conn_arr = calloc(1, sizeof(struct client_arr_t));

        if (NULL == poll_data->conn_arr)
                return -1;

        if (0 > client_arr_init(poll_data->conn_arr, max_size)) {
                return -1;
        }

        poll_data->pollfd_arr = calloc(max_size, sizeof(struct pollfd));

        if (NULL == poll_data->pollfd_arr) {
                return -1;
                client_arr_free(poll_data->conn_arr);
        }

        poll_data->poll_listen_events = poll_listen_events;
        return 0;
}

int poll_data_add_conn(struct poll_data_t *poll_data, const struct conn_t *conn) {
        if (NULL == poll_data || NULL == conn) {
                errno = EINVAL;
                return -1;
        }

        // increments size on success
        int index = client_arr_add(poll_data->conn_arr, conn);
        if (-1 == index) {
                return -1;
        }

        poll_data->pollfd_arr[index].fd = conn->fd;
        poll_data->pollfd_arr[index].events = poll_data->poll_listen_events;

        return index;
}

int poll_data_remove_conn(struct poll_data_t *poll_data, int conn_fd) {
        if (NULL == poll_data || -1 == conn_fd) {
                errno = EINVAL;
                return -1;
        }

        // this decrements size and closes fd
        int index = client_arr_remove(poll_data->conn_arr, conn_fd);

        if (-1 == index) {
                return -1;
        }

        struct pollfd empty_pollfd = {0};

        poll_data->pollfd_arr[index] = poll_data->pollfd_arr[poll_data_get_size(poll_data)];
        poll_data->pollfd_arr[poll_data_get_size(poll_data)] = empty_pollfd;
        
        return 0;
}

bool poll_data_is_full(const struct poll_data_t *poll_data) {
        if (NULL == poll_data) {
                errno = EINVAL;
                return -1;
        }

        return client_arr_is_full(poll_data->conn_arr);
}

size_t poll_data_get_size(const struct poll_data_t *poll_data) {
        if (NULL == poll_data) {
                errno = EINVAL;
                return -1;
        }


        return poll_data->conn_arr->size;
}

void poll_data_free(struct poll_data_t *poll_data) {
        if (NULL == poll_data)
                return;

        client_arr_free(poll_data->conn_arr);
        free(poll_data->pollfd_arr);

        poll_data->conn_arr = NULL;
        poll_data->pollfd_arr = NULL;

        free(poll_data->pollfd_arr);
}

struct conn_t *poll_data_get_by_fd(struct poll_data_t *poll_data, int fd) {
        for (size_t i = 0; i < poll_data->conn_arr->size; ++i) {
                if (fd == poll_data->conn_arr->arr[i]->fd) {
                        return poll_data->conn_arr->arr[i];
                }
        }

        return NULL;
}
