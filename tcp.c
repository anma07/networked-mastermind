#include "tcp.h"
#include "mastermind.h"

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

int play_mastermind_session(int connection_socket, int is_codebreaker) {
    char message[128];

    if (is_codebreaker) {
        if (receive_line(connection_socket, message, sizeof(message)) == -1 ||
            strcmp(message, "READY") != 0) {
            fprintf(stderr, "Failed to start the game.\n");
            return -1;
        }

        printf("\nMASTERMIND: You are guessing the secret code.\n");
        printf("Enter exactly %d digits per guess.\n", CODE_LENGTH);
        printf("Feedback: x = correct position, "
               "o = correct digit, wrong position, "
               "- = digit absent.\n\n");

        for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
            char feedback[CODE_LENGTH + 1];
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

            snprintf(message, sizeof(message), "GUESS|%.*s\n", CODE_LENGTH, input);

            if (send_all(connection_socket, message) == -1 ||
                receive_line(connection_socket, message, sizeof(message)) == -1) {
                fprintf(stderr, "Connection lost during the game.\n");
                return -1;
            }

            if (sscanf(message, "FEEDBACK|%5[^|]|%15s",
                       feedback, state) != 2 ||
                strlen(feedback) != CODE_LENGTH) {
                fprintf(stderr, "Invalid response from opponent.\n");
                return -1;
            }

            printf("Feedback: %s\n", feedback);

            if (strcmp(state, "WIN") == 0) {
                printf("Congratulations! You cracked the code!\n");
                break;
            }

            if (strcmp(state, "LOSE") == 0) {
                printf("No attempts left. You did not crack the code.\n");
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

        if (send_all(connection_socket, "READY\n") == -1) {
            return -1;
        }

        printf("Secret code set. Waiting for guesses...\n");

        for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
            char guess[CODE_LENGTH + 1];
            char feedback[CODE_LENGTH + 1];
            char state[16];
            char extra;

            if (receive_line(connection_socket, message, sizeof(message)) == -1) {
                fprintf(stderr, "Connection lost during the game.\n");
                return -1;
            }

            if (sscanf(message, "GUESS|%5[0-9]%c", guess, &extra) != 1 ||
                !is_valid_guess(guess)) {
                fprintf(stderr, "Invalid guess received.\n");
                return -1;
            }

            calculate_feedback(secret_code, guess, feedback);

            if (strcmp(guess, secret_code) == 0) {
                strcpy(state, "WIN");
            } else if (attempt == MAX_ATTEMPTS - 1) {
                strcpy(state, "LOSE");
            } else {
                strcpy(state, "CONTINUE");
            }

            printf("Opponent guessed %s. Feedback: %s\n", guess, feedback);

            snprintf(message, sizeof(message),
                     "FEEDBACK|%s|%s\n", feedback, state);

            if (send_all(connection_socket, message) == -1) {
                fprintf(stderr, "Failed to send feedback.\n");
                return -1;
            }

            if (strcmp(state, "WIN") == 0) {
                printf("Your opponent cracked the code!\n");
                break;
            }

            if (strcmp(state, "LOSE") == 0) {
                printf("Your opponent ran out of attempts. "
                       "Secret code: %s\n", secret_code);
                break;
            }
        }
    }

    printf("Game session ended.\n");
    return 0;
}
