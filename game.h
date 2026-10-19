#ifndef GAME_H
#define GAME_H

#include <netinet/in.h>
#include <stddef.h>

#include "tcp.h"

int play_mastermind_session(GameConnection *connection, int is_codebreaker);

#endif