
#include "mastermind.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void generate_secret_code(char secret_code[]) {
    for (int position = 0; position < CODE_LENGTH; position++) {
        secret_code[position] = '0' + rand() % NUMBER_OF_DIGITS;
    }

    secret_code[CODE_LENGTH] = '\0';
}

int is_valid_guess(const char guess[]) {
    if (strlen(guess) != CODE_LENGTH) {
        return 0;
    }

    for (int position = 0; position < CODE_LENGTH; position++) {
        if (!isdigit((unsigned char)guess[position])) {
            return 0;
        }
    }

    return 1;
}

void calculate_feedback(const char secret_code[], const char player_guess[], char feedback[]) {
    int correct_positions = 0;
    int correct_digits_wrong_positions = 0;

    int secret_digit_counts[NUMBER_OF_DIGITS] = {0};
    int guess_digit_counts[NUMBER_OF_DIGITS] = {0};

    for (int position = 0; position < CODE_LENGTH; position++) {
        if (secret_code[position] == player_guess[position]) {
            correct_positions++;
        } else {
            secret_digit_counts[secret_code[position] - '0']++;
            guess_digit_counts[player_guess[position] - '0']++;
        }
    }

    for (int digit = 0; digit < NUMBER_OF_DIGITS; digit++) {
        if (secret_digit_counts[digit] < guess_digit_counts[digit]) {
            correct_digits_wrong_positions += secret_digit_counts[digit];
        } else {
            correct_digits_wrong_positions += guess_digit_counts[digit];
        }
    }

    int feedback_position = 0;

    for (int count = 0; count < correct_positions; count++) {
        feedback[feedback_position++] = 'x';
    }

    for (int count = 0;
         count < correct_digits_wrong_positions;
         count++) {
        feedback[feedback_position++] = 'o';
    }

    while (feedback_position < CODE_LENGTH) {
        feedback[feedback_position++] = '-';
    }

    feedback[CODE_LENGTH] = '\0';
}

void display_game_board(
    const char guesses[][CODE_LENGTH + 1],
    const char feedbacks[][CODE_LENGTH + 1],
    int number_of_attempts,
    int show_secret_code,
    const char secret_code[])
{
    printf("\n%-8s %s\n", "Guess", "Feedback");
    printf("--------------------\n");

    for (int attempt_number = 0;
         attempt_number < MAX_ATTEMPTS;
         attempt_number++) {
        if (attempt_number < number_of_attempts) {
            printf("%-8s %s\n",
                   guesses[attempt_number],
                   feedbacks[attempt_number]);
        } else {
            printf("%-8s %s\n", "*****", "*****");
        }
    }

    if (show_secret_code) {
        printf("\nSecret code: %s\n", secret_code);
    }

    printf("\n");
}

int play_mastermind(void) {
    char secret_code[CODE_LENGTH + 1];

    char guesses[MAX_ATTEMPTS][CODE_LENGTH + 1] = {{0}};
    char feedbacks[MAX_ATTEMPTS][CODE_LENGTH + 1] = {{0}};

    char player_input[128];

    srand((unsigned int)time(NULL));
    generate_secret_code(secret_code);

    printf("MASTERMIND\n");
    printf("Guess the secret code of %d digits.\n", CODE_LENGTH);
    printf("Digits range from 0 to 9; repetitions are allowed.\n");
    printf("You have %d attempts.\n\n", MAX_ATTEMPTS);

    printf("Feedback:\n");
    printf("  x = correct digit, correct position\n");
    printf("  o = correct digit, wrong position\n");
    printf("  - = digit not present\n\n");

    int number_of_attempts = 0;

    while (number_of_attempts < MAX_ATTEMPTS) {
        printf("Attempt %d/%d - Enter your guess: ",
               number_of_attempts + 1, MAX_ATTEMPTS);
        fflush(stdout);

        if (fgets(player_input, sizeof(player_input), stdin) == NULL) {
            printf("\nInput ended. Game terminated.\n");
            return 0;
        }

        size_t input_length = strlen(player_input);

        if (input_length > 0 &&
            player_input[input_length - 1] == '\n') {
            player_input[--input_length] = '\0';
        } else if (!feof(stdin)) {
            int character;

            while ((character = getchar()) != '\n' &&
                   character != EOF) {
                /* Discard the remaining input. */
            }

            printf("Invalid input. Enter exactly 5 digits.\n\n");
            continue;
        }

        if (input_length > 0 &&
            player_input[input_length - 1] == '\r') {
            player_input[--input_length] = '\0';
        }

        if (!is_valid_guess(player_input)) {
            printf("Invalid input. Enter exactly 5 digits (0-9).\n\n");
            continue;
        }

        strcpy(guesses[number_of_attempts], player_input);

        calculate_feedback(
            secret_code,
            guesses[number_of_attempts],
            feedbacks[number_of_attempts]
        );

        printf("Feedback: %s\n", feedbacks[number_of_attempts]);

        number_of_attempts++;

        if (strcmp(guesses[number_of_attempts - 1], secret_code) == 0) {
            display_game_board(
                guesses,
                feedbacks,
                number_of_attempts,
                1,
                secret_code
            );

            printf("Congratulations! You cracked the code in %d attempt%s!\n",
                   number_of_attempts,
                   number_of_attempts == 1 ? "" : "s");

            return 1;
        }

        display_game_board(
            guesses,
            feedbacks,
            number_of_attempts,
            0,
            secret_code
        );
    }

    printf("Game over! You ran out of attempts.\n");

    display_game_board(
        guesses,
        feedbacks,
        number_of_attempts,
        1,
        secret_code
    );

    return 0;
}
