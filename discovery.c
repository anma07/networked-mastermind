#include "discovery.h"
#include "mastermind.h"

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "tcp.h"

#define DISCOVERY_MAGIC "MM01"
#define PACKET_SIZE 128
#define POLL_TIMEOUT_MS 200

static int find_player(
    const Player players[],
    int number_of_players,
    const char player_name[],
    const char ip_address[],
    int tcp_port)
{
    for (int player_index = 0;
         player_index < number_of_players;
         player_index++) {

        if (strcmp(players[player_index].name, player_name) == 0 &&
            strcmp(players[player_index].ip_address, ip_address) == 0 &&
            players[player_index].tcp_port == tcp_port) {
            return player_index;
        }
    }

    return -1;
}

static void display_players(
    const Player players[],
    int number_of_players) {
    // printf("\033[2J\033[H");
    printf("          MASTERMIND DISCOVERY\n");

    printf("%-5s %-20s %-16s %-7s %s\n",
           "ID", "Name", "IP Address", "Port", "Last Seen");

    printf("--------------------------------------------------------------\n");

    long current_time = (long)time(NULL);

    for (int player_index = 0;
         player_index < number_of_players;
         player_index++) {

        long seconds_since_seen =
            current_time - players[player_index].last_seen;

        printf("%-5d %-20s %-16s %-7d %ld s ago\n",
               players[player_index].id,
               players[player_index].name,
               players[player_index].ip_address,
               players[player_index].tcp_port,
               seconds_since_seen);
    }

    printf("\nCommands:\n");
    printf("  challenge <ID>  Challenge a player over TCP\n");
    printf("  quit            Exit discovery\n");
    printf("\n> ");
    fflush(stdout);
}

int run_discovery(const char player_name[], int tcp_port, int listening_socket) {
    int discovery_socket;
    int enable_broadcast = 1;
    int enable_address_reuse = 1;

    struct sockaddr_in local_address = {0};
    struct sockaddr_in broadcast_address = {0};

    Player players[MAX_PLAYERS] = {0};
    int number_of_players = 0;
    int next_player_id = 1;

    discovery_socket = socket(AF_INET, SOCK_DGRAM, 0);

    if (discovery_socket == -1) {
        perror("socket");
        return 1;
    }

    if (setsockopt(discovery_socket, SOL_SOCKET, SO_BROADCAST,
                   &enable_broadcast, sizeof(enable_broadcast)) == -1) {
        perror("setsockopt SO_BROADCAST");
        close(discovery_socket);
        return 1;
    }

    if (setsockopt(discovery_socket, SOL_SOCKET, SO_REUSEADDR,
                   &enable_address_reuse,
                   sizeof(enable_address_reuse)) == -1) {
        perror("setsockopt SO_REUSEADDR");
        close(discovery_socket);
        return 1;
    }

    local_address.sin_family = AF_INET;
    local_address.sin_addr.s_addr = htonl(INADDR_ANY);
    local_address.sin_port = htons(DISCOVERY_PORT);

    if (bind(discovery_socket,
             (struct sockaddr *)&local_address,
             sizeof(local_address)) == -1) {
        perror("bind");
        close(discovery_socket);
        return 1;
    }

    broadcast_address.sin_family = AF_INET;
    broadcast_address.sin_port = htons(DISCOVERY_PORT);
    broadcast_address.sin_addr.s_addr = htonl(INADDR_BROADCAST);

    printf("Discovery started for %s.\n", player_name);
    printf("TCP listening port: %d\n", tcp_port);
    printf("UDP discovery port: %d\n", DISCOVERY_PORT);
    printf("Waiting for other players...\n");

    time_t last_broadcast_time = 0;
    int user_wants_to_quit = 0;

    while (!user_wants_to_quit) {
        time_t current_time = time(NULL);

        if (current_time - last_broadcast_time >=
            DISCOVERY_INTERVAL_SECONDS) {

            char outgoing_packet[PACKET_SIZE];

            int packet_length = snprintf(
                outgoing_packet,
                sizeof(outgoing_packet),
                "%s|%d|%s",
                DISCOVERY_MAGIC,
                tcp_port,
                player_name
            );

            if (packet_length < 0 ||
                packet_length >= (int)sizeof(outgoing_packet)) {
                fprintf(stderr, "Discovery packet is too large.\n");
                close(discovery_socket);
                return 1;
            }

            ssize_t bytes_sent = sendto(
                discovery_socket,
                outgoing_packet,
                (size_t)packet_length,
                0,
                (struct sockaddr *)&broadcast_address,
                sizeof(broadcast_address)
            );

            if (bytes_sent == -1) {
                perror("sendto");
            }

            last_broadcast_time = current_time;
        }

        struct pollfd monitored_descriptors[3] = {
            {
                .fd = discovery_socket,
                .events = POLLIN
            },
            {
                .fd = STDIN_FILENO,
                .events = POLLIN
            },
            {
                .fd = listening_socket,
                .events = POLLIN
            }
        };

        int ready_descriptors = poll(
            monitored_descriptors,
            3,
            POLL_TIMEOUT_MS
        );

        if (ready_descriptors == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("poll");
            break;
        }

        if (monitored_descriptors[0].revents & POLLIN) {
            char incoming_packet[PACKET_SIZE];

            struct sockaddr_in sender_address;
            socklen_t sender_address_length = sizeof(sender_address);

            ssize_t bytes_received = recvfrom(
                discovery_socket,
                incoming_packet,
                sizeof(incoming_packet) - 1,
                0,
                (struct sockaddr *)&sender_address,
                &sender_address_length
            );

            if (bytes_received > 0) {
                incoming_packet[bytes_received] = '\0';

                char packet_magic[16];
                char received_name[PLAYER_NAME_LENGTH];
                int received_tcp_port;
                int characters_read = 0;

                int fields_read = sscanf(
                    incoming_packet,
                    "%15[^|]|%d|%31[^|\r\n]%n",
                    packet_magic,
                    &received_tcp_port,
                    received_name,
                    &characters_read
                );

                if (fields_read == 3 &&
                    characters_read == bytes_received &&
                    strcmp(packet_magic, DISCOVERY_MAGIC) == 0 &&
                    received_tcp_port >= 1 &&
                    received_tcp_port <= 65535) {

                    char sender_ip[IP_ADDRESS_LENGTH];

                    if (inet_ntop(
                            AF_INET,
                            &sender_address.sin_addr,
                            sender_ip,
                            sizeof(sender_ip)) == NULL) {
                        continue;
                    }

                    if (strcmp(received_name, player_name) == 0 &&
                        received_tcp_port == tcp_port) {
                        continue;
                    }

                    int existing_player = find_player(
                        players,
                        number_of_players,
                        received_name,
                        sender_ip,
                        received_tcp_port
                    );

                    int new_player = (existing_player == -1);

                    if (existing_player == -1) {
                        if (number_of_players >= MAX_PLAYERS) {
                            continue;
                        }

                        existing_player = number_of_players++;

                        players[existing_player].id = next_player_id++;

                        strcpy(
                            players[existing_player].name,
                            received_name
                        );

                        strcpy(
                            players[existing_player].ip_address,
                            sender_ip
                        );

                        players[existing_player].tcp_port =
                            received_tcp_port;
                    }

                    players[existing_player].last_seen =
                        (long)time(NULL);

                    if (new_player) {
                        display_players(players, number_of_players);
                    }
                }
            }
        }

        if (monitored_descriptors[1].revents & POLLIN) {
            char command[128];

            if (fgets(command, sizeof(command), stdin) == NULL) {
                user_wants_to_quit = 1;
                continue;
            }

            command[strcspn(command, "\n")] = '\0';

            if (strcmp(command, "quit") == 0) {
                user_wants_to_quit = 1;
            } else if (strncmp(command, "challenge ", 10) == 0) {
                char *end_of_id;
                long player_id = strtol(command + 10, &end_of_id, 10);

                while (*end_of_id == ' ' || *end_of_id == '\t') {
                    end_of_id++;
                }

                if (end_of_id == command + 10 ||
                    *end_of_id != '\0' ||
                    player_id < 1 ||
                    player_id > 2147483647L) {
                    printf("Invalid player ID.\n");
                } else {
                    int player_index = -1;

                    for (int i = 0; i < number_of_players; i++) {
                        if (players[i].id == (int)player_id) {
                            player_index = i;
                            break;
                        }
                    }

                    if (player_index == -1) {
                        printf("Player not found.\n");
                    } else {
                        char opponent_name[PLAYER_NAME_LENGTH];

                        int connection_socket = challenge_player(
                            players[player_index].ip_address,
                            players[player_index].tcp_port,
                            player_name,
                            opponent_name,
                            sizeof(opponent_name)
                        );

                        if (connection_socket != -1) {
                            printf("Challenge accepted from %s.\n", opponent_name);

                            play_mastermind_session(connection_socket, 1);

                            close(connection_socket);
                            printf("Returning to discovery.\n");
                            printf("> ");
                            fflush(stdout);
                        }
                    }
                }

                printf("> ");
                fflush(stdout);
            } else {
                printf("Unknown command. Try 'quit' or 'challenge <ID>'.\n");
                printf("> ");
                fflush(stdout);
            }
        }

        if (monitored_descriptors[2].revents & POLLIN) {
            char challenger_name[PLAYER_NAME_LENGTH];

            int connection_socket = accept_challenge_request(
                listening_socket,
                player_name,
                challenger_name,
                sizeof(challenger_name)
            );

            if (connection_socket != -1) {
                printf("Challenge accepted from %s.\n", challenger_name);
                play_mastermind_session(connection_socket, 0);
                close(connection_socket);
                printf("Returning to discovery.\n");
                printf("> ");
                fflush(stdout);
            }
        }

        current_time = time(NULL);

        for (int player_index = 0;
             player_index < number_of_players;) {

            if (current_time - players[player_index].last_seen >=
                PLAYER_TIMEOUT_SECONDS) {

                for (int next_index = player_index;
                     next_index < number_of_players - 1;
                     next_index++) {
                    players[next_index] = players[next_index + 1];
                }

                number_of_players--;

                // display_players(players, number_of_players);
            } else {
                player_index++;
            }
        }
    }

    close(discovery_socket);
    printf("\nDiscovery stopped.\n");

    return 0;
}
