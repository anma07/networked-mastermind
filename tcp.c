#include "tcp.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define CHALLENGE_MESSAGE_LENGTH 128

static int send_all(int connection_socket, const char message[])
{
    size_t total_sent = 0;
    size_t message_length = strlen(message);

    while (total_sent < message_length) {
        ssize_t bytes_sent = send(
            connection_socket,
            message + total_sent,
            message_length - total_sent,
            0
        );

        if (bytes_sent == -1) {
            if (errno == EINTR) {
                continue;
            }

            return -1;
        }

        if (bytes_sent == 0) {
            return -1;
        }

        total_sent += (size_t)bytes_sent;
    }

    return 0;
}

static int receive_line(
    int connection_socket,
    char message[],
    size_t message_capacity)
{
    size_t message_length = 0;

    if (message_capacity < 2) {
        return -1;
    }

    while (message_length < message_capacity - 1) {
        char received_character;

        ssize_t bytes_received = recv(
            connection_socket,
            &received_character,
            1,
            0
        );

        if (bytes_received == -1) {
            if (errno == EINTR) {
                continue;
            }

            return -1;
        }

        if (bytes_received == 0) {
            return -1;
        }

        if (received_character == '\n') {
            message[message_length] = '\0';
            return 0;
        }

        if (received_character == '\r') {
            continue;
        }

        message[message_length++] = received_character;
    }

    message[message_length] = '\0';
    return -1;
}

int create_tcp_listener(int tcp_port)
{
    int listening_socket;
    int reuse_address = 1;

    struct sockaddr_in local_address = {0};

    listening_socket = socket(AF_INET, SOCK_STREAM, 0);

    if (listening_socket == -1) {
        perror("TCP socket");
        return -1;
    }

    setsockopt(
        listening_socket,
        SOL_SOCKET,
        SO_REUSEADDR,
        &reuse_address,
        sizeof(reuse_address)
    );

    local_address.sin_family = AF_INET;
    local_address.sin_addr.s_addr = htonl(INADDR_ANY);
    local_address.sin_port = htons((unsigned short)tcp_port);

    if (bind(
            listening_socket,
            (struct sockaddr *)&local_address,
            sizeof(local_address)) == -1) {
        perror("TCP bind");
        close(listening_socket);
        return -1;
    }

    if (listen(listening_socket, 5) == -1) {
        perror("TCP listen");
        close(listening_socket);
        return -1;
    }

    return listening_socket;
}

int accept_challenge_request(
    int listening_socket,
    const char player_name[],
    char challenger_name[],
    size_t name_capacity)
{
    struct sockaddr_in challenger_address;
    socklen_t address_length = sizeof(challenger_address);

    int connection_socket = accept(
        listening_socket,
        (struct sockaddr *)&challenger_address,
        &address_length
    );

    if (connection_socket == -1) {
        if (errno != EINTR) {
            perror("TCP accept");
        }

        return -1;
    }

    char request[CHALLENGE_MESSAGE_LENGTH];

    if (receive_line(connection_socket, request, sizeof(request)) == -1) {
        close(connection_socket);
        return -1;
    }

    /*
     * Expected format: CHALLENGE|player_name
     */
    const char prefix[] = "CHALLENGE|";

    if (strncmp(request, prefix, sizeof(prefix) - 1) != 0) {
        send_all(connection_socket, "REJECT\n");
        close(connection_socket);
        return -1;
    }

    const char *received_name = request + sizeof(prefix) - 1;

    if (*received_name == '\0' ||
        strlen(received_name) >= name_capacity ||
        strchr(received_name, '|') != NULL) {
        send_all(connection_socket, "REJECT\n");
        close(connection_socket);
        return -1;
    }

    strcpy(challenger_name, received_name);

    printf("\n%s wants to challenge you to Mastermind.\n",
           challenger_name);
    printf("Accept the challenge? Type yes or no: ");
    fflush(stdout);

    char answer[32];

    if (fgets(answer, sizeof(answer), stdin) == NULL) {
        send_all(connection_socket, "REJECT\n");
        close(connection_socket);
        return -1;
    }

    answer[strcspn(answer, "\r\n")] = '\0';

    if (strcmp(answer, "yes") == 0) {
        if (send_all(connection_socket, "ACCEPT\n") == -1) {
            perror("Sending acceptance");
            close(connection_socket);
            return -1;
        }

        printf("Challenge accepted. Connected to %s.\n", challenger_name);

        return connection_socket;
    }

    send_all(connection_socket, "REJECT\n");
    close(connection_socket);

    printf("Challenge rejected. Returning to discovery.\n");
    printf("> ");
    fflush(stdout);

    (void)player_name;
    return -1;
}

int challenge_player(
    const char ip_address[],
    int tcp_port,
    const char player_name[],
    char opponent_name[],
    size_t name_capacity)
{
    int connection_socket;
    struct sockaddr_in opponent_address = {0};

    connection_socket = socket(AF_INET, SOCK_STREAM, 0);

    if (connection_socket == -1) {
        perror("TCP socket");
        return -1;
    }

    opponent_address.sin_family = AF_INET;
    opponent_address.sin_port = htons((unsigned short)tcp_port);

    if (inet_pton(
            AF_INET,
            ip_address,
            &opponent_address.sin_addr) != 1) {
        fprintf(stderr, "Invalid opponent IP address.\n");
        close(connection_socket);
        return -1;
    }

    printf("Connecting to %s:%d...\n", ip_address, tcp_port);

    if (connect(
            connection_socket,
            (struct sockaddr *)&opponent_address,
            sizeof(opponent_address)) == -1) {
        perror("TCP connect");
        close(connection_socket);
        return -1;
    }

    char request[CHALLENGE_MESSAGE_LENGTH];

    int request_length = snprintf(
        request,
        sizeof(request),
        "CHALLENGE|%s\n",
        player_name
    );

    if (request_length < 0 ||
        request_length >= (int)sizeof(request) ||
        send_all(connection_socket, request) == -1) {
        fprintf(stderr, "Could not send challenge request.\n");
        close(connection_socket);
        return -1;
    }

    char response[CHALLENGE_MESSAGE_LENGTH];

    if (receive_line(connection_socket, response, sizeof(response)) == -1) {
        fprintf(stderr, "Opponent disconnected before responding.\n");
        close(connection_socket);
        return -1;
    }

    if (strcmp(response, "ACCEPT") != 0) {
        printf("%s rejected the challenge.\n", ip_address);
        close(connection_socket);
        return -1;
    }

    if (strlen(ip_address) >= name_capacity) {
        close(connection_socket);
        return -1;
    }

    strcpy(opponent_name, ip_address);

    printf("Challenge accepted! TCP connection established.\n");

    return connection_socket;
}
