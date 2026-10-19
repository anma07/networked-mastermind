#ifndef MASTERMIND_H
#define MASTERMIND_H

#define CODE_LENGTH 5
#define MAX_ATTEMPTS 12
#define NUMBER_OF_DIGITS 10

void generate_secret_code(char secret_code[]);

int is_valid_guess(const char guess[]);

void calculate_feedback(const char secret_code[], const char player_guess[],
                        char feedback[]);

void display_game_board(const char guesses[][CODE_LENGTH + 1],
                        const char feedbacks[][CODE_LENGTH + 1],
                        int number_of_attempts, int show_secret_code,
                        const char secret_code[]);

int play_mastermind(void);

#endif
