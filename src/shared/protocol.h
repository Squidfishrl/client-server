#ifndef __PROTOCOL_H__
#define __PROTOCOL_H__

#include <stdint.h>
#include <unistd.h>
#include <stdbool.h>

#define PORT 9999
#define LISTEN_IP "127.0.0.1"
#define MAX_CONNS 8
#define MAX_BACKLOG_CONNS 8

#define PROT_VERSION 5

#define PROT_HANDSHAKE_REQUEST  0x01
#define PROT_HANDSHAKE_RESPONSE 0x02

#define MAX_PDU_LEN 256

#define MSG_TYPE_SORTING_REQUEST 0
#define MSG_TYPE_SORTING_PERMIT 1
#define MSG_TYPE_SORTING_NO_PERMIT 2
#define MSG_TYPE_ARRAY_DATA 3
#define MSG_TYPE_SORTED_ARRAY_DATA 4

enum arr_type_e {
        ARR_TYPE_INT64,
        ARR_TYPE_INT32,
        ARR_TYPE_INT16,
        ARR_TYPE_INT8,
        ARR_TYPE_DOUBLE,
        ARR_TYPE_FLOAT,

        ARRAY_TYPE_COUNT,
};

struct sorting_meta_t {
        enum arr_type_e array_type;
        bool ascending;
        size_t array_size;
        uint8_t worker_threads;
};

struct protocol_header_t {
        uint16_t type;
        uint16_t length;
};

int protocol_send_sort_request(int sock_fd, struct sorting_meta_t *sorting_data);

ssize_t protocol_send_message(int sock_fd, uint16_t type, uint16_t payload_size, void *payload);

// caller is responsible for freeing returned data
char *protocol_receive_message(int sock_fd, struct protocol_header_t *header);

#endif // !__PROTOCOL_H__
