#include "tcp.h"
#include "mastermind.h"

#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define CHALLENGE_MESSAGE_LENGTH 128


static int send_all(int socket_fd, const char message[])
{
    size_t total_sent = 0;
    size_t message_length = strlen(message);

    while (total_sent < message_length) {
        ssize_t bytes_sent = send(
            socket_fd,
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
    int socket_fd,
    char message[],
    size_t message_capacity)
{
    size_t message_length = 0;

    if (message_capacity < 2) {
        return -1;
    }

    while (message_length < message_capacity - 1) {
        char character;

        ssize_t bytes_received = recv(
            socket_fd,
            &character,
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

        if (character == '\n') {
            message[message_length] = '\0';
            return 0;
        }

        if (character != '\r') {
            message[message_length++] = character;
        }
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


int create_udp_socket(int udp_port)
{
    int socket_fd;
    int reuse_address = 1;

    struct sockaddr_in local_address = {0};

    socket_fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (socket_fd == -1) {
        perror("UDP socket");
        return -1;
    }

    if (setsockopt(
            socket_fd,
            SOL_SOCKET,
            SO_REUSEADDR,
            &reuse_address,
            sizeof(reuse_address)) == -1) {

        perror("UDP SO_REUSEADDR");
        close(socket_fd);
        return -1;
    }

    local_address.sin_family = AF_INET;
    local_address.sin_addr.s_addr = htonl(INADDR_ANY);
    local_address.sin_port = htons((unsigned short)udp_port);

    if (bind(
            socket_fd,
            (struct sockaddr *)&local_address,
            sizeof(local_address)) == -1) {

        perror("UDP bind");
        close(socket_fd);
        return -1;
    }

    return socket_fd;
}


static int send_udp_message(
    int socket_fd,
    const struct sockaddr_in *peer,
    const char message[])
{
    ssize_t sent = sendto(
        socket_fd,
        message,
        strlen(message),
        0,
        (const struct sockaddr *)peer,
        sizeof(*peer)
    );

    return sent == (ssize_t)strlen(message) ? 0 : -1;
}


static int receive_udp_message(
    int socket_fd,
    char message[],
    size_t message_capacity,
    struct sockaddr_in *sender)
{
    socklen_t sender_length = sizeof(*sender);

    ssize_t received = recvfrom(
        socket_fd,
        message,
        message_capacity - 1,
        0,
        (struct sockaddr *)sender,
        &sender_length
    );

    if (received < 0) {
        if (errno == EINTR) {
            return -1;
        }

        return -1;
    }

    message[received] = '\0';
    return 0;
}


int accept_challenge_request(
    int listening_socket,
    const char player_name[],
    char challenger_name[],
    size_t name_capacity,
    int use_udp,
    GameConnection *connection)
{
    char request[CHALLENGE_MESSAGE_LENGTH];

    struct sockaddr_in challenger_address = {0};

    if (use_udp) {
        if (receive_udp_message(
                listening_socket,
                request,
                sizeof(request),
                &challenger_address) == -1) {

            return -1;
        }
    } else {
        int connection_socket = accept(
            listening_socket,
            (struct sockaddr *)&challenger_address,
            &(socklen_t){sizeof(challenger_address)}
        );

        if (connection_socket == -1) {
            if (errno != EINTR) {
                perror("TCP accept");
            }

            return -1;
        }

        if (receive_line(
                connection_socket,
                request,
                sizeof(request)) == -1) {

            close(connection_socket);
            return -1;
        }

        connection->socket_fd = connection_socket;
    }

    const char prefix[] = "CHALLENGE|";

    if (strncmp(request, prefix, strlen(prefix)) != 0) {
        if (!use_udp) {
            send_all(connection->socket_fd, "REJECT\n");
            close(connection->socket_fd);
        }

        return -1;
    }

    const char *received_name = request + strlen(prefix);

    if (*received_name == '\0' ||
        strlen(received_name) >= name_capacity ||
        strchr(received_name, '|') != NULL) {

        if (!use_udp) {
            send_all(connection->socket_fd, "REJECT\n");
            close(connection->socket_fd);
        }

        return -1;
    }

    strcpy(challenger_name, received_name);

    printf("\n%s wants to challenge you to Mastermind.\n",
           challenger_name);
    printf("Accept the challenge? Type yes or no: ");
    fflush(stdout);

    char answer[32];

    if (fgets(answer, sizeof(answer), stdin) == NULL) {
        return -1;
    }

    answer[strcspn(answer, "\r\n")] = '\0';

    if (strcmp(answer, "yes") == 0) {

        if (use_udp) {
            if (send_udp_message(
                    listening_socket,
                    &challenger_address,
                    "ACCEPT") == -1) {

                return -1;
            }

            connection->socket_fd = listening_socket;
            connection->peer = challenger_address;
            connection->use_udp = 1;
        } else {
            if (send_all(connection->socket_fd, "ACCEPT\n") == -1) {
                close(connection->socket_fd);
                return -1;
            }

            connection->peer = challenger_address;
            connection->use_udp = 0;
        }

        printf("Challenge accepted. Connected to %s.\n",
               challenger_name);

        return 0;
    }

    if (use_udp) {
        send_udp_message(
            listening_socket,
            &challenger_address,
            "REJECT"
        );
    } else {
        send_all(connection->socket_fd, "REJECT\n");
        close(connection->socket_fd);
    }

    printf("Challenge rejected. Returning to discovery.\n");
    printf("> ");
    fflush(stdout);

    (void)player_name;

    return -1;
}


int challenge_player(
    int socket_fd,
    const char ip_address[],
    int port,
    const char player_name[],
    char opponent_name[],
    size_t name_capacity,
    int use_udp,
    GameConnection *connection)
{
    struct sockaddr_in opponent_address = {0};

    opponent_address.sin_family = AF_INET;
    opponent_address.sin_port = htons((unsigned short)port);

    if (inet_pton(
            AF_INET,
            ip_address,
            &opponent_address.sin_addr) != 1) {

        fprintf(stderr, "Invalid opponent IP address.\n");
        return -1;
    }

    char request[CHALLENGE_MESSAGE_LENGTH];

    int request_length = snprintf(
        request,
        sizeof(request),
        "CHALLENGE|%s%s",
        player_name,
        use_udp ? "" : "\n"
    );

    if (request_length < 0 ||
        request_length >= (int)sizeof(request)) {

        return -1;
    }

    printf("Connecting to %s:%d...\n", ip_address, port);

    if (use_udp) {

        if (send_udp_message(
                socket_fd,
                &opponent_address,
                request) == -1) {

            perror("UDP challenge");
            return -1;
        }

        char response[32];
        struct sockaddr_in sender;

        if (receive_udp_message(
                socket_fd,
                response,
                sizeof(response),
                &sender) == -1) {

            fprintf(stderr, "Opponent disconnected before responding.\n");
            return -1;
        }

        if (sender.sin_addr.s_addr != opponent_address.sin_addr.s_addr ||
            sender.sin_port != opponent_address.sin_port) {

            return -1;
        }

        if (strcmp(response, "ACCEPT") != 0) {
            printf("%s rejected the challenge.\n", ip_address);
            return -1;
        }

        connection->socket_fd = socket_fd;
        connection->peer = opponent_address;
        connection->use_udp = 1;

    } else {

        int connection_socket = socket(AF_INET, SOCK_STREAM, 0);

        if (connection_socket == -1) {
            perror("TCP socket");
            return -1;
        }

        if (connect(
                connection_socket,
                (struct sockaddr *)&opponent_address,
                sizeof(opponent_address)) == -1) {

            perror("TCP connect");
            close(connection_socket);
            return -1;
        }

        if (send_all(connection_socket, request) == -1) {
            close(connection_socket);
            return -1;
        }

        char response[CHALLENGE_MESSAGE_LENGTH];

        if (receive_line(
                connection_socket,
                response,
                sizeof(response)) == -1) {

            fprintf(stderr,
                    "Opponent disconnected before responding.\n");

            close(connection_socket);
            return -1;
        }

        if (strcmp(response, "ACCEPT") != 0) {
            printf("%s rejected the challenge.\n", ip_address);
            close(connection_socket);
            return -1;
        }

        connection->socket_fd = connection_socket;
        connection->peer = opponent_address;
        connection->use_udp = 0;
    }

    if (strlen(ip_address) >= name_capacity) {
        return -1;
    }

    strcpy(opponent_name, ip_address);

    printf("Challenge accepted! Game connection established.\n");

    return 0;
}


int play_mastermind_session(
    GameConnection *connection,
    int is_codebreaker)
{
    char message[128];

    char guesses[MAX_ATTEMPTS][CODE_LENGTH + 1] = {{0}};
    char feedbacks[MAX_ATTEMPTS][CODE_LENGTH + 1] = {{0}};

    if (is_codebreaker) {

        if (game_receive(
                connection,
                message,
                sizeof(message)) < 0 ||
            strcmp(message, "READY") != 0) {

            fprintf(stderr, "Failed to start the game.\n");
            return -1;
        }

        printf("\nMASTERMIND: You are guessing the secret code.\n");
        printf("Enter exactly %d digits per guess.\n", CODE_LENGTH);
        printf("Feedback: x = correct position, "
               "o = correct digit, wrong position, "
               "- = digit absent.\n\n");

        for (int attempt = 0;
             attempt < MAX_ATTEMPTS;
             attempt++) {

            char state[16];
            char input[128];

            printf("Attempt %d/%d - Enter your guess: ",
                   attempt + 1, MAX_ATTEMPTS);
            fflush(stdout);

            if (fgets(input, sizeof(input), stdin) == NULL) {
                return -1;
            }

            input[strcspn(input, "\r\n")] = '\0';

            if (!is_valid_guess(input)) {
                printf("Invalid guess. Enter exactly %d digits (0-9).\n",
                       CODE_LENGTH);
                attempt--;
                continue;
            }

            strcpy(guesses[attempt], input);

            snprintf(
                message,
                sizeof(message),
                "GUESS|%s",
                guesses[attempt]
            );

            if (game_send(connection, message) == -1 ||
                game_receive(connection, message, sizeof(message)) < 0) {

                fprintf(stderr, "Connection lost during the game.\n");
                return -1;
            }

            if (sscanf(
                    message,
                    "FEEDBACK|%5[^|]|%15s",
                    feedbacks[attempt],
                    state) != 2 ||
                strlen(feedbacks[attempt]) != CODE_LENGTH) {

                fprintf(stderr, "Invalid response from opponent.\n");
                return -1;
            }

            printf("Feedback: %s\n", feedbacks[attempt]);

            if (strcmp(state, "LOSE") == 0) {

                if (game_receive(
                        connection,
                        message,
                        sizeof(message)) < 0 ||
                    sscanf(message, "SECRET|%5s", input) != 1 ||
                    !is_valid_guess(input)) {

                    fprintf(stderr,
                            "Could not receive the secret code.\n");
                    return -1;
                }

                display_game_board(
                    guesses,
                    feedbacks,
                    attempt + 1,
                    1,
                    input
                );

                printf(
                    "No attempts left. The secret code was %s.\n",
                    input
                );

                break;
            }

            display_game_board(
                guesses,
                feedbacks,
                attempt + 1,
                strcmp(state, "WIN") == 0,
                guesses[attempt]
            );

            if (strcmp(state, "WIN") == 0) {
                printf("Congratulations! You cracked the code!\n");
                break;
            }
        }

        } else {
        char secret_code[CODE_LENGTH + 1];
        char input[128];

        printf("\nMASTERMIND: Choose a secret code for your opponent.\n");

        do {
            printf("Enter exactly %d digits (0-9): ", CODE_LENGTH);
            fflush(stdout);

            if (fgets(input, sizeof(input), stdin) == NULL) {
                return -1;
            }

            input[strcspn(input, "\r\n")] = '\0';

            if (!is_valid_guess(input)) {
                printf("Invalid code. Try again.\n");
            }
        } while (!is_valid_guess(input));

        strcpy(secret_code, input);

        if (game_send(connection, "READY") == -1) {
            return -1;
        }

        printf("Secret code set. Waiting for guesses...\n");

        for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
            char guess[CODE_LENGTH + 1];
            char feedback[CODE_LENGTH + 1];
            char state[16];

            if (game_receive(connection, message, sizeof(message)) < 0) {
                fprintf(stderr, "Connection lost during the game.\n");
                return -1;
            }

            if (sscanf(message, "GUESS|%5[0-9]", guess) != 1 ||
                !is_valid_guess(guess)) {
                fprintf(stderr, "Invalid guess received.\n");
                return -1;
            }

            printf("\nOpponent guessed: %s\n", guess);

            /* Feena enters the feedback manually. */
            while (1) {
                printf("Enter feedback (x, o, -): ");
                fflush(stdout);

                if (fgets(feedback, sizeof(feedback), stdin) == NULL) {
                    return -1;
                }

                feedback[strcspn(feedback, "\r\n")] = '\0';

                if (strlen(feedback) != CODE_LENGTH) {
                    printf("Feedback must contain exactly %d characters.\n",
                           CODE_LENGTH);
                    continue;
                }

                int valid = 1;

                for (int i = 0; i < CODE_LENGTH; i++) {
                    if (feedback[i] != 'x' &&
                        feedback[i] != 'o' &&
                        feedback[i] != '-') {
                        valid = 0;
                        break;
                    }
                }

                if (valid) {
                    break;
                }

                printf("Use only x, o, and -.\n");
            }

            strcpy(guesses[attempt], guess);
            strcpy(feedbacks[attempt], feedback);

            if (strcmp(feedback, "xxxxx") == 0) {
                strcpy(state, "WIN");
            } else if (attempt == MAX_ATTEMPTS - 1) {
                strcpy(state, "LOSE");
            } else {
                strcpy(state, "CONTINUE");
            }

            snprintf(message, sizeof(message),
                     "FEEDBACK|%s|%s", feedback, state);

            if (game_send(connection, message) == -1) {
                fprintf(stderr, "Failed to send feedback.\n");
                return -1;
            }

            if (strcmp(state, "LOSE") == 0) {
                snprintf(message, sizeof(message),
                         "SECRET|%s", secret_code);

                if (game_send(connection, message) == -1) {
                    return -1;
                }

                display_game_board(
                    guesses, feedbacks, attempt + 1, 1, secret_code
                );

                printf("Your opponent ran out of attempts. "
                       "Secret code: %s\n", secret_code);
                break;
            }

            display_game_board(
                guesses,
                feedbacks,
                attempt + 1,
                strcmp(state, "WIN") == 0,
                secret_code
            );

            if (strcmp(state, "WIN") == 0) {
                printf("Your opponent cracked the code!\n");
                break;
            }
        }
    }
    return 0;
}