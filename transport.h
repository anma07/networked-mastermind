
#ifndef TRANSPORT_H
#define TRANSPORT_H

#include <netinet/in.h>
#include <stddef.h>

typedef struct {
  int socket_fd;
  int use_udp;
  struct sockaddr_in peer;
} GameConnection;

int game_send(GameConnection *connection, const char *message);
int game_receive(GameConnection *connection, char *buffer,
                 size_t buffer_capacity);

#endif
