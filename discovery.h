#ifndef DISCOVERY_H
#define DISCOVERY_H

#define DISCOVERY_PORT 8081
#define DISCOVERY_INTERVAL_SECONDS 5
#define PLAYER_TIMEOUT_SECONDS 15
#define MAX_PLAYERS 64
#define PLAYER_NAME_LENGTH 32
#define IP_ADDRESS_LENGTH 16

typedef struct {
    int id;
    char name[PLAYER_NAME_LENGTH];
    char ip_address[IP_ADDRESS_LENGTH];
    int port;
    int cost_cutting;
    long last_seen;
} Player;

int run_discovery(
    const char player_name[],
    int port,
    int game_socket,
    int cost_cutting
);

#endif