#ifndef GAME_H
#define GAME_H

#include <stddef.h>
#include <netinet/in.h>

#include "tcp.h"

int play_mastermind_session(
    GameConnection *connection,
    int is_codebreaker
);

#endif