# Mastermind

A peer-to-peer, terminal-based implementation of the classic Mastermind game in C, built using POSIX sockets with automatic LAN discovery and support for both TCP and reliable UDP communication.

The project explores low-level network programming and the implementation of reliability mechanisms over connectionless transport protocols without relying on external networking libraries.

## Features

- Automatic peer discovery using UDP broadcasts.
- Peer-to-peer multiplayer over a local area network.
- Player discovery, challenges and session management.
- Persistent TCP connections for gameplay.
- Custom reliable data transfer over UDP.
- Real-time game state synchronization.
- Connection failure detection and recovery.
- Colour-coded terminal interface.
- Timestamped network event logging.

## Architecture

```text
       Player A                  Player B
    +------------+            +------------+
    |  Game UI   |            |  Game UI   |
    +------------+            +------------+
    | Game Logic |            | Game Logic |
    +------------+            +------------+
    | Transport  |<---------->| Transport  |
    +------------+  TCP/UDP   +------------+
    | Discovery  |<---------->| Discovery  |
    +------------+ UDP Bcast  +------------+
```

Both players run the same executable. There is no dedicated central server.

### Peer Discovery

Players discover other instances of the application on the local network through periodic UDP broadcasts.

Each discovery packet contains a protocol identifier, player name and listening port. Inactive peers are automatically removed from the list of available players.

### TCP Communication

By default, gameplay uses a persistent TCP connection established between two players after a challenge is accepted.

The connection provides bidirectional communication for exchanging guesses, feedback and game state.

### Reliable UDP Communication

The application also supports an alternative UDP-based transport mechanism that implements reliability at the application layer.

This includes:

- Packet fragmentation
- Sequence numbering
- Packet acknowledgements (ACKs)
- Timeout-based retransmission
- Out-of-order packet handling
- Message reassembly
- Non-blocking transmission

These mechanisms allow reliable message exchange over UDP despite the absence of built-in delivery and ordering guarantees.

## Build

### Prerequisites

- Linux
- GCC with C23 support
- GNU Make
- POSIX sockets

### Compilation

```bash
make
```

## Usage

Start the application:

```bash
./mastermind
```

Run using reliable UDP instead of TCP:

```bash
./mastermind --cost-cutting
```

Enable network event logging:

```bash
./mastermind --log
```

Enable both:

```bash
./mastermind --cost-cutting --log
```

Both players must be connected to the same local network and use compatible transport modes.

## Gameplay

1. Enter a player name.
2. Discover available players on the local network.
3. Challenge another player using `challenge <ID>`.
4. The initiating player sets a secret five-digit sequence.
5. The codebreaker attempts to guess the sequence within 12 attempts.

Feedback is represented using three symbols:

| Symbol | Meaning |
| --- | --- |
| `x` | Correct digit in the correct position |
| `o` | Correct digit in the wrong position |
| `-` | Incorrect digit |

The game ends when the secret sequence is guessed correctly or all attempts are exhausted.

## Technical Concepts

- Socket programming
- TCP and UDP transport protocols
- Application-layer reliability
- Network discovery
- Message framing
- Event-driven I/O
- Distributed state synchronization
- Connection lifecycle management

## Background

Originally developed as part of the Operating Systems and Networks course at IIIT Hyderabad.
