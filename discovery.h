
#ifndef DISCOVERY_H
#define DISCOVERY_H

#define DISCOVERY_PORT 8081
#define DISCOVERY_INTERVAL_SECONDS 2
#define PLAYER_TIMEOUT_SECONDS 5
#define MAX_PLAYERS 64
#define PLAYER_NAME_LENGTH 32
#define IP_ADDRESS_LENGTH 16

typedef struct {
    int id;
    char name[PLAYER_NAME_LENGTH];
    char ip_address[IP_ADDRESS_LENGTH];
    int tcp_port;
    long last_seen;
} Player;

int run_discovery(
    const char player_name[],
    int tcp_port,
    int listening_socket
);

#endif
