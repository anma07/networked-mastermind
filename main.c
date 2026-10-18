#include "discovery.h"
#include "mastermind.h"
#include "tcp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char *argv[]) {
    int cost_cutting = 0;

    if (argc == 2 &&
        strcmp(argv[1], "--cost-cutting") == 0) {

        cost_cutting = 1;

    } else if (argc > 1) {

        fprintf(
            stderr,
            "Usage: %s [--cost-cutting]\n",
            argv[0]
        );

        return 1;
    }

    char player_name[PLAYER_NAME_LENGTH];
    char port_input[32];

    printf("Enter your player name: ");

    if (fgets(
            player_name,
            sizeof(player_name),
            stdin) == NULL) {

        fprintf(stderr, "Could not read player name.\n");
        return 1;
    }

    player_name[strcspn(player_name, "\r\n")] = '\0';

    if (player_name[0] == '\0' ||
        strchr(player_name, '|') != NULL) {

        fprintf(
            stderr,
            "Name cannot be empty or contain '|'.\n"
        );

        return 1;
    }

    printf(
        "Enter your %s listening port (e.g. 8080): ",
        cost_cutting ? "UDP" : "TCP"
    );

    if (fgets(
            port_input,
            sizeof(port_input),
            stdin) == NULL) {

        fprintf(stderr, "Could not read port.\n");
        return 1;
    }

    char *end_of_input;

    long port = strtol(
        port_input,
        &end_of_input,
        10
    );

    while (*end_of_input == ' ' ||
           *end_of_input == '\t' ||
           *end_of_input == '\n' ||
           *end_of_input == '\r') {

        end_of_input++;
    }

    if (end_of_input == port_input ||
        *end_of_input != '\0' ||
        port < 1 ||
        port > 65535) {

        fprintf(stderr, "Invalid port number.\n");
        return 1;
    }

    int game_socket;

    if (cost_cutting) {
        game_socket = create_udp_socket((int)port);
    } else {
        game_socket = create_tcp_listener((int)port);
    }

    if (game_socket == -1) {
        return 1;
    }

    int result = run_discovery(
        player_name,
        (int)port,
        game_socket,
        cost_cutting
    );

    close(game_socket);

    return result;
}