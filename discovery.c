#include "discovery.h"
#include "mastermind.h"
#include "tcp.h"

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define DISCOVERY_MAGIC "MM01"
#define PACKET_SIZE 128
#define POLL_TIMEOUT_MS 200


static int find_player(
    const Player players[],
    int number_of_players,
    const char player_name[],
    const char ip_address[],
    int port,
    int cost_cutting)
{
    for (int i = 0; i < number_of_players; i++) {
        if (strcmp(players[i].name, player_name) == 0 &&
            strcmp(players[i].ip_address, ip_address) == 0 &&
            players[i].port == port &&
            players[i].cost_cutting == cost_cutting) {

            return i;
        }
    }

    return -1;
}


static void display_players(
    const Player players[],
    int number_of_players)
{
    printf("\n          MASTERMIND DISCOVERY\n");

    printf(
        "%-5s %-20s %-16s %-7s %-6s %s\n",
        "ID",
        "Name",
        "IP Address",
        "Port",
        "Mode",
        "Last Seen"
    );

    printf(
        "-----------------------------------------------------------------\n"
    );

    long current_time = (long)time(NULL);

    for (int i = 0; i < number_of_players; i++) {

        long seconds_since_seen =
            current_time - players[i].last_seen;

        printf(
            "%-5d %-20s %-16s %-7d %-6s %ld s ago\n",
            players[i].id,
            players[i].name,
            players[i].ip_address,
            players[i].port,
            players[i].cost_cutting ? "UDP" : "TCP",
            seconds_since_seen
        );
    }

    printf("\nCommands:\n");
    printf("  challenge <ID>  Challenge a player\n");
    printf("  quit             Exit discovery\n");
    printf("\n> ");
    fflush(stdout);
}


int run_discovery(
    const char player_name[],
    int port,
    int game_socket,
    int cost_cutting)
{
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
        perror("Discovery socket");
        return 1;
    }

    if (setsockopt(
            discovery_socket,
            SOL_SOCKET,
            SO_BROADCAST,
            &enable_broadcast,
            sizeof(enable_broadcast)) == -1) {

        perror("setsockopt SO_BROADCAST");
        close(discovery_socket);
        return 1;
    }

    if (setsockopt(
            discovery_socket,
            SOL_SOCKET,
            SO_REUSEADDR,
            &enable_address_reuse,
            sizeof(enable_address_reuse)) == -1) {

        perror("setsockopt SO_REUSEADDR");
        close(discovery_socket);
        return 1;
    }

    local_address.sin_family = AF_INET;
    local_address.sin_addr.s_addr = htonl(INADDR_ANY);
    local_address.sin_port = htons(DISCOVERY_PORT);

    if (bind(
            discovery_socket,
            (struct sockaddr *)&local_address,
            sizeof(local_address)) == -1) {

        perror("Discovery bind");
        close(discovery_socket);
        return 1;
    }

    broadcast_address.sin_family = AF_INET;
    broadcast_address.sin_port = htons(DISCOVERY_PORT);
    broadcast_address.sin_addr.s_addr =
        htonl(INADDR_BROADCAST);

    printf("Discovery started for %s.\n", player_name);

    if (cost_cutting) {
        printf("Game transport: UDP (cost-cutting)\n");
    } else {
        printf("Game transport: TCP\n");
    }

    printf("Game port: %d\n", port);
    printf("UDP discovery port: %d\n", DISCOVERY_PORT);
    printf("Waiting for other players...\n");

    time_t last_broadcast_time = 0;

    while (1) {

        time_t current_time = time(NULL);

        if (current_time - last_broadcast_time >=
            DISCOVERY_INTERVAL_SECONDS) {

            char outgoing_packet[PACKET_SIZE];

            int packet_length = snprintf(
                outgoing_packet,
                sizeof(outgoing_packet),
                "%s|%s|%d|%s",
                DISCOVERY_MAGIC,
                cost_cutting ? "UDP" : "TCP",
                port,
                player_name
            );

            if (packet_length < 0 ||
                packet_length >= (int)sizeof(outgoing_packet)) {

                fprintf(stderr,
                        "Discovery packet is too large.\n");

                close(discovery_socket);
                return 1;
            }

            sendto(
                discovery_socket,
                outgoing_packet,
                (size_t)packet_length,
                0,
                (struct sockaddr *)&broadcast_address,
                sizeof(broadcast_address)
            );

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
                .fd = game_socket,
                .events = POLLIN
            }
        };

        int ready = poll(
            monitored_descriptors,
            3,
            POLL_TIMEOUT_MS
        );

        if (ready == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("poll");
            break;
        }

        /*
         * Discovery packets.
         */
        if (monitored_descriptors[0].revents & POLLIN) {

            char incoming_packet[PACKET_SIZE];

            struct sockaddr_in sender_address;
            socklen_t sender_length =
                sizeof(sender_address);

            ssize_t bytes_received = recvfrom(
                discovery_socket,
                incoming_packet,
                sizeof(incoming_packet) - 1,
                0,
                (struct sockaddr *)&sender_address,
                &sender_length
            );

            if (bytes_received <= 0) {
                continue;
            }

            incoming_packet[bytes_received] = '\0';

            char packet_magic[16];
            char transport[8];
            char received_name[PLAYER_NAME_LENGTH];
            int received_port;
            int characters_read = 0;

            int fields_read = sscanf(
                incoming_packet,
                "%15[^|]|%7[^|]|%d|%31[^|\r\n]%n",
                packet_magic,
                transport,
                &received_port,
                received_name,
                &characters_read
            );

            if (fields_read != 4 ||
                characters_read != bytes_received ||
                strcmp(packet_magic, DISCOVERY_MAGIC) != 0 ||
                received_port < 1 ||
                received_port > 65535) {

                continue;
            }

            int received_cost_cutting =
                strcmp(transport, "UDP") == 0;

            if (strcmp(transport, "TCP") != 0 &&
                strcmp(transport, "UDP") != 0) {

                continue;
            }

            char sender_ip[IP_ADDRESS_LENGTH];

            if (inet_ntop(
                    AF_INET,
                    &sender_address.sin_addr,
                    sender_ip,
                    sizeof(sender_ip)) == NULL) {

                continue;
            }

            /*
             * Don't display ourselves.
             */
            if (strcmp(received_name, player_name) == 0 &&
                received_port == port &&
                received_cost_cutting == cost_cutting) {

                continue;
            }

            int player_index = find_player(
                players,
                number_of_players,
                received_name,
                sender_ip,
                received_port,
                received_cost_cutting
            );

            if (player_index == -1) {

                if (number_of_players >= MAX_PLAYERS) {
                    continue;
                }

                player_index = number_of_players++;

                players[player_index].id = next_player_id++;

                strcpy(
                    players[player_index].name,
                    received_name
                );

                strcpy(
                    players[player_index].ip_address,
                    sender_ip
                );

                players[player_index].port =
                    received_port;

                players[player_index].cost_cutting =
                    received_cost_cutting;
            }

            players[player_index].last_seen =
                (long)time(NULL);

            display_players(
                players,
                number_of_players
            );
        }

        /*
         * User commands.
         */
        if (monitored_descriptors[1].revents & POLLIN) {

            char command[128];

            if (fgets(
                    command,
                    sizeof(command),
                    stdin) == NULL) {

                break;
            }

            command[strcspn(command, "\r\n")] = '\0';

            if (strcmp(command, "quit") == 0) {
                break;
            }

            if (strncmp(command, "challenge ", 10) == 0) {

                char *end_of_id;

                long player_id = strtol(
                    command + 10,
                    &end_of_id,
                    10
                );

                while (*end_of_id == ' ' ||
                       *end_of_id == '\t') {
                    end_of_id++;
                }

                if (end_of_id == command + 10 ||
                    *end_of_id != '\0' ||
                    player_id < 1) {

                    printf("Invalid player ID.\n");
                    continue;
                }

                int player_index = -1;

                for (int i = 0;
                     i < number_of_players;
                     i++) {

                    if (players[i].id == player_id) {
                        player_index = i;
                        break;
                    }
                }

                if (player_index == -1) {
                    printf("Player not found.\n");
                    continue;
                }

                /*
                 * Don't allow mixing normal TCP and
                 * cost-cutting UDP games.
                 */
                if (players[player_index].cost_cutting !=
                    cost_cutting) {

                    printf(
                        "That player is using a different "
                        "transport mode.\n"
                    );

                    continue;
                }

                char opponent_name[PLAYER_NAME_LENGTH];

                GameConnection connection = {0};

                if (challenge_player(
                        game_socket,
                        players[player_index].ip_address,
                        players[player_index].port,
                        player_name,
                        opponent_name,
                        sizeof(opponent_name),
                        cost_cutting,
                        &connection) == 0) {

                    printf(
                        "Challenge accepted from %s.\n",
                        opponent_name
                    );

                    play_mastermind_session(
                        &connection,
                        1
                    );

                    if (!cost_cutting) {
                        close(connection.socket_fd);
                    }

                    printf("Returning to discovery.\n");
                    printf("> ");
                    fflush(stdout);
                }

                continue;
            }

            printf(
                "Unknown command. Try 'quit' or "
                "'challenge <ID>'.\n"
            );

            printf("> ");
            fflush(stdout);
        }

        /*
         * Incoming game challenge.
         */
        if (monitored_descriptors[2].revents & POLLIN) {

            char challenger_name[PLAYER_NAME_LENGTH];

            GameConnection connection = {0};

            if (accept_challenge_request(
                    game_socket,
                    player_name,
                    challenger_name,
                    sizeof(challenger_name),
                    cost_cutting,
                    &connection) == 0) {

                printf(
                    "Challenge accepted from %s.\n",
                    challenger_name
                );

                play_mastermind_session(
                    &connection,
                    0
                );

                if (!cost_cutting) {
                    close(connection.socket_fd);
                }

                printf("Returning to discovery.\n");
                printf("> ");
                fflush(stdout);
            }
        }

        /*
         * Remove players that haven't sent a
         * discovery packet recently.
         */
        current_time = time(NULL);

        for (int i = 0; i < number_of_players;) {

            if (current_time - players[i].last_seen >=
                PLAYER_TIMEOUT_SECONDS) {

                for (int j = i;
                     j < number_of_players - 1;
                     j++) {

                    players[j] = players[j + 1];
                }

                number_of_players--;
            } else {
                i++;
            }
        }
    }

    close(discovery_socket);

    printf("\nDiscovery stopped.\n");

    return 0;
}