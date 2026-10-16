#ifndef TCP_H
#define TCP_H

#include <stddef.h>

int create_tcp_listener(int tcp_port);

int accept_challenge_request(
    int listening_socket,
    const char player_name[],
    char challenger_name[],
    size_t name_capacity
);

int challenge_player(
    const char ip_address[],
    int tcp_port,
    const char player_name[],
    char opponent_name[],
    size_t name_capacity
);

int play_mastermind_session(int connection_socket, int is_codebreaker);

#endif
