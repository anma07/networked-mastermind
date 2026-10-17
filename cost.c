#include "cost.h"

#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <arpa/inet.h>

#define CHUNK_SIZE 64
#define HEADER_SIZE 11
#define ACK_SIZE 7
#define MAX_MESSAGE_SIZE 4096
#define MAX_CHUNKS ((MAX_MESSAGE_SIZE + CHUNK_SIZE - 1) / CHUNK_SIZE)
#define RETRY_INTERVAL_MS 100

#define DATA_PACKET 1
#define ACK_PACKET 2

static void write_number(unsigned char *buffer, uint32_t number)
{
    number = htonl(number);
    memcpy(buffer, &number, sizeof(number));
}

static uint32_t read_number(const unsigned char *buffer)
{
    uint32_t number;
    memcpy(&number, buffer, sizeof(number));
    return ntohl(number);
}

static void write_sequence(unsigned char *buffer, uint16_t sequence)
{
    sequence = htons(sequence);
    memcpy(buffer, &sequence, sizeof(sequence));
}

static uint16_t read_sequence(const unsigned char *buffer)
{
    uint16_t sequence;
    memcpy(&sequence, buffer, sizeof(sequence));
    return ntohs(sequence);
}

static int send_packet(
    int socket_fd,
    const struct sockaddr_in *peer,
    const unsigned char *packet,
    size_t packet_size)
{
    ssize_t sent = sendto(
        socket_fd, packet, packet_size, 0,
        (const struct sockaddr *)peer, sizeof(*peer));

    if (sent == -1) {
        if (errno == EINTR) {
            return 1;
        }

        perror("sendto");
        return -1;
    }

    return (size_t)sent == packet_size ? 0 : -1;
}

static long elapsed_milliseconds(
    const struct timespec *start,
    const struct timespec *end)
{
    return (end->tv_sec - start->tv_sec) * 1000L
         + (end->tv_nsec - start->tv_nsec) / 1000000L;
}

int cost_send_message(
    int socket_fd,
    const struct sockaddr_in *peer,
    const char *message)
{
    size_t message_length = strlen(message);

    if (message_length == 0 || message_length > MAX_MESSAGE_SIZE) {
        fprintf(stderr, "Invalid message size.\n");
        return -1;
    }

    uint16_t total_chunks = (uint16_t)(
        (message_length + CHUNK_SIZE - 1) / CHUNK_SIZE);

    struct timespec last_sent[MAX_CHUNKS] = {0};
    int acknowledged[MAX_CHUNKS] = {0};

    unsigned char packets[MAX_CHUNKS][HEADER_SIZE + CHUNK_SIZE];

    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) {
        perror("clock_gettime");
        return -1;
    }

    uint32_t transfer_id =
        (uint32_t)now.tv_nsec ^ (uint32_t)now.tv_sec;

    for (uint16_t i = 0; i < total_chunks; i++) {
        size_t offset = (size_t)i * CHUNK_SIZE;
        size_t remaining = message_length - offset;
        uint16_t length = (uint16_t)(
            remaining < CHUNK_SIZE ? remaining : CHUNK_SIZE);

        packets[i][0] = DATA_PACKET;
        write_number(packets[i] + 1, transfer_id);
        write_sequence(packets[i] + 5, i);
        write_sequence(packets[i] + 7, total_chunks);
        write_sequence(packets[i] + 9, length);

        memset(packets[i] + HEADER_SIZE, 0, CHUNK_SIZE);
        memcpy(packets[i] + HEADER_SIZE, message + offset, length);
    }

    int remaining_chunks = total_chunks;

    /* Send the chunks first instead of waiting for each ACK. */
    for (uint16_t i = 0; i < total_chunks; i++) {
        int result;

        do {
            result = send_packet(
                socket_fd, peer, packets[i], sizeof(packets[i]));
        } while (result == 1);

        if (result == -1 ||
            clock_gettime(CLOCK_MONOTONIC, &last_sent[i]) == -1) {
            return -1;
        }
    }

    while (remaining_chunks > 0) {
        struct pollfd descriptor = {
            .fd = socket_fd,
            .events = POLLIN
        };

        int ready = poll(&descriptor, 1, 10);

        if (ready == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("poll");
            return -1;
        }

        if (ready > 0 && (descriptor.revents & POLLIN)) {
            unsigned char packet[ACK_SIZE];
            struct sockaddr_in sender;
            socklen_t sender_length = sizeof(sender);

            ssize_t received = recvfrom(
                socket_fd, packet, sizeof(packet), 0,
                (struct sockaddr *)&sender, &sender_length);

            if (received != ACK_SIZE || packet[0] != ACK_PACKET ||
                sender.sin_addr.s_addr != peer->sin_addr.s_addr ||
                sender.sin_port != peer->sin_port ||
                read_number(packet + 1) != transfer_id) {
                continue;
            }

            uint16_t sequence = read_sequence(packet + 5);

            if (sequence < total_chunks && !acknowledged[sequence]) {
                acknowledged[sequence] = 1;
                remaining_chunks--;
            }
        }

        if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) {
            return -1;
        }

        for (uint16_t i = 0; i < total_chunks; i++) {
            if (acknowledged[i] ||
                elapsed_milliseconds(&last_sent[i], &now) <
                    RETRY_INTERVAL_MS) {
                continue;
            }

            int result;

            do {
                result = send_packet(
                    socket_fd, peer, packets[i], sizeof(packets[i]));
            } while (result == 1);

            if (result == -1 ||
                clock_gettime(CLOCK_MONOTONIC, &last_sent[i]) == -1) {
                return -1;
            }
        }
    }

    return 0;
}

int cost_receive_message(
    int socket_fd,
    struct sockaddr_in *peer,
    char *buffer,
    size_t buffer_capacity)
{
    unsigned char chunks[MAX_CHUNKS][CHUNK_SIZE] = {{0}};
    uint16_t lengths[MAX_CHUNKS] = {0};
    int received_chunks[MAX_CHUNKS] = {0};

    uint32_t transfer_id = 0;
    uint16_t total_chunks = 0;
    int number_received = 0;
    int transfer_started = 0;

    while (1) {
        unsigned char packet[HEADER_SIZE + CHUNK_SIZE];
        struct sockaddr_in sender;
        socklen_t sender_length = sizeof(sender);

        ssize_t received = recvfrom(
            socket_fd, packet, sizeof(packet), 0,
            (struct sockaddr *)&sender, &sender_length);

        if (received == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("recvfrom");
            return -1;
        }

        if (received != (ssize_t)sizeof(packet) ||
            packet[0] != DATA_PACKET) {
            continue;
        }

        uint32_t incoming_id = read_number(packet + 1);
        uint16_t sequence = read_sequence(packet + 5);
        uint16_t incoming_total = read_sequence(packet + 7);
        uint16_t length = read_sequence(packet + 9);

        if (incoming_total == 0 || incoming_total > MAX_CHUNKS ||
            sequence >= incoming_total ||
            length == 0 || length > CHUNK_SIZE) {
            continue;
        }

        if (!transfer_started) {
            transfer_id = incoming_id;
            total_chunks = incoming_total;
            *peer = sender;
            transfer_started = 1;
        }

        if (incoming_id != transfer_id ||
            incoming_total != total_chunks ||
            sender.sin_addr.s_addr != peer->sin_addr.s_addr ||
            sender.sin_port != peer->sin_port) {
            continue;
        }

        unsigned char ack[ACK_SIZE];
        ack[0] = ACK_PACKET;
        write_number(ack + 1, transfer_id);
        write_sequence(ack + 5, sequence);

        int result;

        do {
            result = send_packet(socket_fd, peer, ack, sizeof(ack));
        } while (result == 1);

        if (result == -1) {
            return -1;
        }

        if (!received_chunks[sequence]) {
            memcpy(chunks[sequence], packet + HEADER_SIZE, length);
            lengths[sequence] = length;
            received_chunks[sequence] = 1;
            number_received++;
        }

        if (number_received == total_chunks) {
            size_t message_length = 0;

            for (uint16_t i = 0; i < total_chunks; i++) {
                message_length += lengths[i];
            }

            if (message_length + 1 > buffer_capacity) {
                fprintf(stderr, "Receive buffer is too small.\n");
                return -1;
            }

            size_t offset = 0;

            for (uint16_t i = 0; i < total_chunks; i++) {
                memcpy(buffer + offset, chunks[i], lengths[i]);
                offset += lengths[i];
            }

            buffer[offset] = '\0';
            return 0;
        }
    }
}