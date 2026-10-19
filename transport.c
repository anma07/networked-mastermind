#include "transport.h"
#include "cost.h"
#include "logg.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define TCP_MESSAGE_LIMIT 4096

int game_send(GameConnection *connection, const char *message) {
    if (connection == NULL || message == NULL) {
        return -1;
    }

    size_t length = strlen(message);

    if (connection->use_udp) {
        char buffer[TCP_MESSAGE_LIMIT + 1];

        if (length > TCP_MESSAGE_LIMIT) {
            errno = EMSGSIZE;
            return -1;
        }

        memcpy(buffer, message, length);

        if (length > 0 && buffer[length - 1] == '\n') {
            length--;
        }

        buffer[length] = '\0';

        int result = cost_send_message(
            connection->socket_fd,
            &connection->peer,
            buffer
        );

        if (result == 0) {
            logger_event("SEND", buffer);
        }

        return result;
    }

    int add_newline = (length == 0 || message[length - 1] != '\n');

    if (length + (size_t)add_newline > TCP_MESSAGE_LIMIT) {
        errno = EMSGSIZE;
        return -1;
    }

    char buffer[TCP_MESSAGE_LIMIT + 1];
    memcpy(buffer, message, length);

    if (add_newline) {
        buffer[length++] = '\n';
    }

    size_t sent = 0;

    while (sent < length) {
        ssize_t result = send(
            connection->socket_fd,
            buffer + sent,
            length - sent,
            0
        );

        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        if (result == 0) {
            errno = EPIPE;
            return -1;
        }

        sent += (size_t)result;
    }

    buffer[length] = '\0';
    logger_event("SEND", buffer);
    return 0;
}

int game_receive(GameConnection *connection, char *buffer,
                 size_t buffer_capacity)
{
    if (connection == NULL || buffer == NULL || buffer_capacity < 2) {
        errno = EINVAL;
        return -1;
    }

    if (connection->use_udp) {
        int result = cost_receive_message(
            connection->socket_fd,
            &connection->peer,
            buffer,
            buffer_capacity
        );

        if (result < 0) {
            return -1;
        }

        size_t length = strlen(buffer);
        if (length > 0 && buffer[length - 1] == '\n') {
            buffer[length - 1] = '\0';
            result--;
        }

        logger_event("RECEIVE", buffer);
        return result;
    }

    size_t received = 0;

    while (received < buffer_capacity - 1) {
        char character;
        ssize_t result = recv(
            connection->socket_fd,
            &character,
            1,
            0
        );

        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        if (result == 0) {
            if (received == 0) {
                return 0;
            }
            break;
        }

        if (character == '\n') {
            break;
        }

        if (character != '\r') {
            buffer[received++] = character;
        }
    }

    buffer[received] = '\0';

    if (received > 0) {
        logger_event("RECEIVE", buffer);
    }

    return (int)received;
}
