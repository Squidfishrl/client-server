#ifndef __PROTOCOL_H__
#define __PROTOCOL_H__

#include <stdint.h>
#include <unistd.h>
#include <stdbool.h>

#define DEFAULT_PORT 9999
#define DEFAULT_LISTEN_IP "127.0.0.1"
#define MAX_CONNS 8
#define MAX_WORKER_THREADS 16
#define MAX_BACKLOG_CONNS 8

#define PROT_VERSION 11

//#define MAX_PDU_LEN 256

#define MSG_TYPE_SORTING_REQUEST 0
#define MSG_TYPE_REFUSE_SORTING 1
#define MSG_TYPE_ACCEPT_SORTING 2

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

struct unsorted_arr_t {
        struct sorting_meta_t *meta;
        void *arr;
};

struct sort_time_t {
        double cpu_time;
        double perceived_time;
};


struct sorting_meta_t {
        enum arr_type_e array_type;
        bool ascending;
        size_t array_size;
        uint8_t worker_threads;
};

struct sorted_arr_t {
        struct sorting_meta_t meta;
        struct sort_time_t time;
        void *arr;
};

struct protocol_header_t {
        uint16_t type;
        uint16_t length;
};

int protocol_send_sort_request(int sock_fd, struct sorting_meta_t *sorting_data);

int protocol_send_arr_data(int sock_fd, struct unsorted_arr_t *arr_data);

int protocol_send_sorted_arr_data(int sock_fd, struct sorted_arr_t *arr_data);

ssize_t protocol_send_message(int sock_fd, uint16_t type, uint16_t payload_size, void *payload);

// caller is responsible for freeing returned data
char *protocol_receive_message(int sock_fd, struct protocol_header_t *header);

uint8_t protocol_arr_type_size(enum arr_type_e type);

#endif // !__PROTOCOL_H__
