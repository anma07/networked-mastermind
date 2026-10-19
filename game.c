#include "tcp.h"
#include "mastermind.h"
#include "game.h"

#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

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