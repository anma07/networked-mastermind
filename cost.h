#ifndef COST_H
#define COST_H

#include <stddef.h>
#include <netinet/in.h>

int cost_send_message(
    int socket_fd,
    const struct sockaddr_in *peer,
    const char *message
);

int cost_receive_message(
    int socket_fd,
    struct sockaddr_in *peer,
    char *buffer,
    size_t buffer_capacity
);

#endif