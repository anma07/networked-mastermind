#include "logg.h"

#include <stdio.h>
#include <sys/time.h>
#include <time.h>

static FILE *log_file = NULL;

int logger_init(int enabled) {
    if (!enabled) {
        return 0;
    }

    log_file = fopen("log.txt", "a");

    if (log_file == NULL) {
        perror("log.txt");
        return -1;
    }

    return 0;
}

void logger_event(const char *direction, const char *event) {
    if (log_file == NULL || direction == NULL || event == NULL) {
        return;
    }

    char time_buffer[30];
    struct timeval tv;
    time_t current_time;

    if (gettimeofday(&tv, NULL) == -1) {
        return;
    }

    current_time = tv.tv_sec;

    if (strftime(time_buffer, sizeof(time_buffer),
                 "%Y-%m-%d %H:%M:%S",
                 localtime(&current_time)) == 0) {
        return;
    }

    fprintf(log_file, "[%s.%06ld] [%s] %s\n",
            time_buffer, (long)tv.tv_usec, direction, event);

    fflush(log_file);
}

void logger_close(void) {
    if (log_file != NULL) {
        fclose(log_file);
        log_file = NULL;
    }
}