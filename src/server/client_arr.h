#ifndef __CLIENT_ARR_H__
#define __CLIENT_ARR_H__

#include <stdbool.h>

#include "../shared/conn.h"

struct client_arr_t {
        struct conn_t **arr;
        size_t max_size;
        size_t size;
};

int client_arr_init(struct client_arr_t *clients, size_t max_size);
void client_arr_free(struct client_arr_t *clients);

struct conn_t *client_arr_get(const struct client_arr_t *clients, size_t index);

// Return -1 if connection array is already full. Sets errno. Return index
// where data is written on success.
int client_arr_add(struct client_arr_t *clients, const struct conn_t *client_data);

// Reutrn -1 on error and set errno. On success, return close target fd and 
// return index of removed fd. 
int client_arr_remove(struct client_arr_t *clients, int fd);

bool client_arr_is_full(struct client_arr_t *clients);

//size_t client_arr_get_active_count(const struct client_arr_t *clients);
//ssize_t client_arr_find_empty_slot(const struct client_arr_t *clients);


// TODO: reset client_arr by fd

#endif // !__CLIENT_ARR_H__
