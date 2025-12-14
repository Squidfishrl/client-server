#include <err.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>

#include "client_data.h"
#include "../shared/lib/th_pool.h"

static bool is_valid_sorting_request(struct sorting_meta_t *meta);

void *handle_data(void *args) {
        struct client_thread_args_t *data = args;

        if (NULL == data) {
                return NULL;
                errno = EINVAL;
        }

        struct server_response_t *response = malloc(sizeof(struct server_response_t));

        if (NULL == response) {
                warn("malloc");
                return NULL;
        }

        switch(data->header.type) {
                case MSG_TYPE_SORTING_REQUEST:
                        if (is_valid_sorting_request((struct sorting_meta_t *)data->payload)) {
                                response->header.type = MSG_TYPE_SORTING_NO_PERMIT;
                                response->header.length = 0;
                        } else {
                                response->header.type = MSG_TYPE_SORTING_PERMIT;
                                response->header.length = 0;
                        }
                        
                        break;
                default:
                        warn("Invalid message type received");
                        break;
        }


        response->sock_fd = data->conn->fd;
        response->payload = NULL;

        if (0 != th_pool_add_response(data->th_pool, (void *)response)) {
                warn("th_pool_add_response");
                free(data->payload);
                free(data);
                return NULL;
        }

        // Don't care about what the actual event count of eventfd is. That is,
        // it's not necessary to avoid race conditions here.
        uint64_t event_cnt = 1;
        if (sizeof(event_cnt) != write(data->eventfd, &event_cnt, sizeof(event_cnt))) {
                warn("write");
        }

        free(data->payload);
        free(data);

        return NULL;
}

static bool is_valid_sorting_request(struct sorting_meta_t *meta) {
        if (meta->array_type >= ARRAY_TYPE_COUNT) {
                // don't grant permission
                return false;
        }

        // TODO: mutex protected variable in arguments that counts how many threads are remaining
        if (meta->worker_threads > 4) {
                return false;
        }
        

        // grant permission
        return true;
}

