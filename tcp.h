#ifndef TCP_H
#define TCP_H

#include <netinet/in.h>
#include <stddef.h>

#include "transport.h"

int create_tcp_listener(int tcp_port);

int create_udp_socket(int udp_port);

int accept_challenge_request(int listening_socket, const char player_name[],
                             char challenger_name[], size_t name_capacity,
                             int use_udp, GameConnection *connection);

int challenge_player(int socket_fd, const char ip_address[], int port,
                     const char player_name[], char opponent_name[],
                     size_t name_capacity, int use_udp,
                     GameConnection *connection);

int play_mastermind_session(GameConnection *connection, int is_codebreaker);

#endif