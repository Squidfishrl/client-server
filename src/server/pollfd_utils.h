#ifndef __POLLFD_UTILS_H__
#define __POLLFD_UTILS_H__

#include <errno.h>
#include <string.h>
#include <sys/poll.h>
#include <stdbool.h>

#include "client_arr.h"

struct poll_data_t {
        struct pollfd *pollfd_arr;
        struct client_arr_t *conn_arr;

        // events that we care about
        int poll_listen_events;
};


int poll_data_init(struct poll_data_t *poll_data, size_t max_size, int poll_listen_events);

int poll_data_add_conn(struct poll_data_t *poll_data, const struct conn_t *conn);

int poll_data_remove_conn(struct poll_data_t *poll_data, int conn_fd);
void poll_data_free(struct poll_data_t *poll_data);

bool poll_data_is_full(const struct poll_data_t *poll_data);
struct conn_t *poll_data_get_by_fd(struct poll_data_t *poll_data, int fd);
size_t poll_data_get_size(const struct poll_data_t *poll_data);



#endif  // !__POLLFD_UTILS_H__
