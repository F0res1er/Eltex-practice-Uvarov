#ifndef HEADER_H
#define HEADER_H

#include <stdio.h>
#include <stdint.h>

#define CHAT_PORT 51000
#define DNS_PORT 53
#define BUFFER_SIZE 65536

int create_socket(void);
int analyze_packet(const unsigned char *buffer, size_t length, uint16_t port, double elapsed, FILE *result);

#endif