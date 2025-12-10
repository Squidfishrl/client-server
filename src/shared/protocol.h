#ifndef __PROTOCOL_H__
#define __PROTOCOL_H__

#include <stdint.h>
#include <unistd.h>
#define PORT 9999
#define LISTEN_IP "127.0.0.1"
#define MAX_CONNS 8
#define MAX_BACKLOG_CONNS 8

#define PROT_VERSION 5

#define PROT_HANDSHAKE_REQUEST  0x01
#define PROT_HANDSHAKE_RESPONSE 0x02

#define MAX_PDU_LEN 256


struct protocol_header_t {
        uint16_t type;
        uint16_t length;
};

int transmit(int dest_fd, struct protocol_header_t header, const char *data);
char *receive(int src_fd, struct protocol_header_t *header);

ssize_t protocol_send_message(int sock_fd, uint16_t type, uint16_t payload_size, void *payload);
ssize_t protocol_receive_message(int sock_fd, struct protocol_header_t *header, void *payload);

#endif // !__PROTOCOL_H__
