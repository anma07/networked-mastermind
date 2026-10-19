#ifndef GAME_H
#define GAME_H

#include <netinet/in.h>
#include <stddef.h>

#include "tcp.h"

typedef enum {
  ROLE_MASTERMIND = 0,
  ROLE_CODEBREAKER = 1
} GameRole;

int play_mastermind_session(GameConnection *connection, GameRole role);

#endif