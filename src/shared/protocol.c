#include <asm-generic/errno-base.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <err.h>
#include <string.h>

#include "protocol.h"

static ssize_t send_all(int sock_fd, void *buf, size_t size) {
        size_t total_sent = 0;

        while (total_sent < size) {
                ssize_t sent = send(sock_fd,
                                    (const char *)buf + total_sent,
                                    size - total_sent,
                                    0);

                if (-1 == sent) {
                        warn("send");
                        return -1;
                }

                if (0 == sent) {
                        printf("Connection closed\n");
                        break;
                }

                total_sent += sent;
        }

        return total_sent;
}

static ssize_t send_header(int sock_fd, uint16_t type, uint16_t payload_size) {
        struct protocol_header_t header = {
                .type = htons(type),
                .length = htons(payload_size)
        };
        
        ssize_t header_bytes_sent = send_all(sock_fd, &header, sizeof(header));

        if (sizeof(header) != header_bytes_sent) {
                if (-1 == header_bytes_sent) {
                        warn("send_all (header)");
                }

                return -1;
        }

        return header_bytes_sent;
}

static ssize_t send_payload(int sock_fd, void *payload, uint16_t size) {
        if (NULL == payload || 0 == size) {
                errno = EINVAL;
                return -1;
        }

        char *buf_ptr = payload;
        // if data is odd bytes, last byte remains unchanged
        for (int i = 0; i < size / 2; ++i) {
                uint16_t *value = (uint16_t *)&buf_ptr[i * 2];
                *value = htons(*value);
        }

        ssize_t payload_bytes_sent = send_all(sock_fd, payload, size);

        // convert payload back to host order so that it may be usable after
        // function call
        buf_ptr = payload;
        for (int i = 0; i < size / 2; ++i) {
                uint16_t *value = (uint16_t *)&buf_ptr[i * 2];
                *value = ntohs(*value);
        }

        if (size != payload_bytes_sent) {
                if (-1 == payload_bytes_sent) {
                        warn("send_all (payload)");
                }

                return -1;
        }

        return payload_bytes_sent;
}

ssize_t protocol_send_message(int sock_fd, uint16_t type, uint16_t payload_size, void *payload) {

        ssize_t header_bytes_sent = send_header(sock_fd, type, payload_size);

        if (-1 == header_bytes_sent)
                return -1;

        if (0 == payload_size)
                return header_bytes_sent;

        ssize_t payload_bytes_sent = send_payload(sock_fd, payload, payload_size);

        if (-1 == payload_bytes_sent)
                return -1;

        return payload_bytes_sent + header_bytes_sent;
}

static ssize_t receive_all(int sock_fd, void *buf, size_t size) {
        size_t total_received = 0;

        while (total_received < size) {
                ssize_t received = recv(sock_fd,
                                        (char *)buf + total_received,
                                        size - total_received,
                                        0);

                if (-1 == received) {
                        warn("recv");
                        return -1;
                }

                if (0 == received) {
                        warnx("Connection closed");
                        break;
                }

                total_received += received;
        }

        return total_received;
}

// user is responsible for freeing data
char *protocol_receive_message(int sock_fd, struct protocol_header_t *header) {
        ssize_t header_bytes_received = receive_all(sock_fd, header, sizeof(*header));

        if (sizeof(*header) != header_bytes_received) {
                if (-1 == header_bytes_received) {
                        warn("receive_all (header)");
                }

                return NULL;
        }

        header->type = ntohs(header->type);
        header->length = ntohs(header->length);

        if (0 == header->length) {
                return malloc(0);
        }

        char *payload = malloc(header->length);

        if (NULL == payload) {
                warn("malloc");
                return NULL;
        }

        ssize_t payload_bytes_received = receive_all(sock_fd, payload, header->length);

        if (header->length != payload_bytes_received) {
                if (-1 == payload_bytes_received) {
                        warn("receive_all (payload)");
                }

                free(payload);
                return NULL;
        }

        char *buf_ptr = payload;
        // if data is odd bytes, last byte remains unchanged
        for (int i = 0; i < header->length / 2; ++i) {
                uint16_t *value = (uint16_t *)&buf_ptr[i * 2];
                *value = ntohs(*value);
        }

        return payload;
}

int protocol_send_sort_request(int sock_fd, struct sorting_meta_t *sorting_data) {
        if (sizeof(struct sorting_meta_t) + sizeof(struct protocol_header_t) !=
                protocol_send_message(
                        sock_fd,
                        MSG_TYPE_SORTING_REQUEST,
                        sizeof(struct sorting_meta_t),
                        sorting_data
                )
        ) {

                return -1;
        }
        
        return 0;
}

int protocol_send_arr_data(int sock_fd, struct unsorted_arr_t *arr_data) {
        uint8_t type_size = protocol_arr_type_size(arr_data->meta->array_type);
        if (0 == type_size)
                return -1;

        size_t arr_byte_size = arr_data->meta->array_size * type_size;
        size_t payload_size = sizeof(struct sorting_meta_t) + arr_byte_size;

        if (-1 == send_header(sock_fd, MSG_TYPE_ARRAY_DATA, payload_size))
                return -1;
        if (-1 == send_payload(sock_fd, arr_data->meta, sizeof(struct sorting_meta_t)))
                return -1;
        if (-1 == send_payload(sock_fd, arr_data->arr, arr_byte_size))
                return -1;

        return 0;
}

int protocol_send_sorted_arr_data(int sock_fd, struct sorted_arr_t *arr_data) {
        uint8_t type_size = protocol_arr_type_size(arr_data->meta.array_type);
        if (0 == type_size)
                return -1;

        size_t arr_byte_size = arr_data->meta.array_size * type_size;
        size_t payload_size = sizeof(struct sorting_meta_t) + sizeof(struct sort_time_t) + arr_byte_size;

        if (-1 == send_header(sock_fd, MSG_TYPE_SORTED_ARRAY_DATA, payload_size))
                return -1;

        if (-1 == send_payload(sock_fd, &arr_data->meta, sizeof(struct sorting_meta_t)))
                return -1;

        if (-1 == send_payload(sock_fd, &arr_data->time, sizeof(struct sort_time_t)))
                return -1;

        if (-1 == send_payload(sock_fd, arr_data->arr, arr_byte_size))
                return -1;

        return 0;
}

uint8_t protocol_arr_type_size(enum arr_type_e type) {
        switch (type) {
                case ARR_TYPE_INT8:
                        return 1;
                case ARR_TYPE_INT16:
                        return 2;
                case ARR_TYPE_INT32:
                case ARR_TYPE_FLOAT:
                        return 4;
                case ARR_TYPE_INT64:
                case ARR_TYPE_DOUBLE:
                        return 8;
                default:
                        return 0;
        }
}
