#ifndef __CLIENT_DATA_H__
#define __CLIENT_DATA_H__

#include "../shared/protocol.h"
#include "../shared/conn.h"

struct client_thread_args_t {
        struct conn_t *conn;
        struct th_pool_t *th_pool;
        char *payload;

        struct protocol_header_t header;
        int eventfd;
};

struct server_response_t {
        int sock_fd;

        struct protocol_header_t header;
        void *payload;
};

void *handle_data(void *args);

#endif // !__CLIENT_DATA_H__
