#include "discovery.h"
#include "mastermind.h"
#include "tcp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void) {
    char player_name[PLAYER_NAME_LENGTH];
    char port_input[32];

    printf("Enter your player name: ");

    if (fgets(player_name, sizeof(player_name), stdin) == NULL) {
        fprintf(stderr, "Could not read player name.\n");
        return 1;
    }

    player_name[strcspn(player_name, "\n")] = '\0';

    if (player_name[0] == '\0' ||
        strchr(player_name, '|') != NULL) {
        fprintf(stderr, "Name cannot be empty or contain '|'.\n");
        return 1;
    }

    printf("Enter your TCP listening port (e.g. 8080): ");

    if (fgets(port_input, sizeof(port_input), stdin) == NULL) {
        fprintf(stderr, "Could not read port.\n");
        return 1;
    }

    char *end_of_input;
    long tcp_port = strtol(port_input, &end_of_input, 10);

    while (*end_of_input == ' ' ||
           *end_of_input == '\t' ||
           *end_of_input == '\n' ||
           *end_of_input == '\r') {
        end_of_input++;
    }

    if (end_of_input == port_input ||
        *end_of_input != '\0' ||
        tcp_port < 1 ||
        tcp_port > 65535) {
        fprintf(stderr, "Invalid port number.\n");
        return 1;
    }

    int listening_socket = create_tcp_listener((int)tcp_port);

    if (listening_socket == -1) {
        return 1;
    }

    int result = run_discovery(
        player_name,
        (int)tcp_port,
        listening_socket
    );

    close(listening_socket);

    return result;
}