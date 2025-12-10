#include "client_arr.h"

#include <err.h>
#include <errno.h>
#include <unistd.h>
#include <stdlib.h>

// On error return -1 if invalid argument, -2 if alloc error, sets errno.
// On success return 0
int client_arr_init(struct client_arr_t *clients, size_t max_size) {
        if (NULL == clients) {
                errno = EINVAL;
                return -1;
        }

        clients->arr = calloc(max_size, sizeof(struct conn_t *));
        clients->max_size = max_size;
        clients->size = 0;

        if (NULL == clients->arr)
                return -2;


        for (size_t i = 0; i < max_size; ++i) {
                clients->arr[i] = calloc(1, sizeof(struct conn_t));

                if (NULL == clients->arr[i]) {
                        client_arr_free(clients);
                        return -2;
                }

                clients->arr[i]->fd = -1;
        }

        return 0;
}

void client_arr_free(struct client_arr_t *clients) {
        for (size_t i = 0; i < clients->size; ++i) {

                if (-1 != clients->arr[i]->fd) {
                        if (-1 == close(clients->arr[i]->fd)) {
                                warn("close");
                        }
                }

                free(clients->arr[i]);
                clients->arr[i] = NULL;
        }

        free(clients->arr);
        clients->arr = NULL;
}

static int client_arr_set(struct client_arr_t *clients, size_t index, const struct conn_t *client_data) {
        if (index > clients->size || NULL == clients) {
                errno = EINVAL;
                return -1;
        }

        clients->arr[index]->fd = client_data->fd;
        clients->arr[index]->address = client_data->address;

        return 0;
}

struct conn_t *client_arr_get(const struct client_arr_t *clients, size_t index) {
        if (index >= clients->size || NULL == clients) {
                errno = EINVAL;
                return NULL;
        }

        return clients->arr[index];
}

int client_arr_add(struct client_arr_t *clients, const struct conn_t *client_data) {
        if (client_arr_is_full(clients)) {
                errno = ENOMEM;
                return -1;
        }

        ++clients->size;

        if (-1 == client_arr_set(clients, clients->size - 1, client_data)) {
                return -1;
        }

        return clients->size - 1;
}


int client_arr_remove(struct client_arr_t *clients, int fd) {
        if (NULL == clients || fd < 0) {
                errno = EINVAL;
                return -1;
        }

        for (size_t i = 0; i < clients->size; ++i) {
                if (fd == clients->arr[i]->fd) {
                        if (-1 == close(clients->arr[i]->fd))
                                warn("close");

                        client_arr_set(clients, i, clients->arr[clients->size - 1]);

                        struct conn_t empty_conn = {0};
                        client_arr_set(clients, clients->size - 1, &empty_conn);

                        --clients->size;

                        return i;
                }
        }

        return -1;
}

bool client_arr_is_full(struct client_arr_t *clients) {
        return clients->size == clients->max_size;
}
