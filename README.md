# Multi-Client TCP Chat Server

A concurrent TCP chat server and fuzzing client system implemented in C.

This project was developed as part of a Systems Programming course at Simon Fraser University. It demonstrates socket programming, concurrent client handling, custom binary protocols, randomized testing, and coordinated client-server termination.

## Features

- Multi-client TCP server
- Concurrent client connections
- Ordered message broadcasting
- Custom binary messaging protocol
- Automated fuzzing client for randomized testing
- Client response logging
- Two-phase commit protocol for coordinated termination

## Technologies

- C
- TCP/IP socket programming
- POSIX threads
- CMake
- Linux/Unix

## Project Structure

```text
.
├── src/
│   ├── server.c    # TCP chat server
│   └── client.c    # Client and fuzzing implementation
└── README.md
