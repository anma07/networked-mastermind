#ifndef LOGG_H
#define LOGG_H

#include <stddef.h>

int logger_init(int enabled);
void logger_event(const char *direction, const char *event);
void logger_close(void);

#endif