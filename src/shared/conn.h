#ifndef __CONN_H__
#define __CONN_H__

#include <netinet/in.h>

struct conn_t {
        int fd;
        struct sockaddr_in address;
};

#endif  // !__CONN_H__
