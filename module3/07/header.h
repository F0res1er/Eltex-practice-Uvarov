#ifndef HEADER_H
#define HEADER_H

#include <signal.h>
#include <stddef.h>
#include <stdint.h>

#define PORT 51000
#define NAME_SIZE 32
#define TEXT_SIZE 512
#define MAX_CLIENTS 32

enum MessageType {
    MSG_JOIN = 1,
    MSG_TEXT,
    MSG_LEAVE,
    MSG_FILE_START,
    MSG_FILE_DATA,
    MSG_FILE_END
};

typedef struct {
    uint16_t size;
    uint8_t type;
    uint8_t sender;
    char name[NAME_SIZE];
    char text[TEXT_SIZE];
} Message;

extern volatile sig_atomic_t running;

int setup_signals();
int create_server_socket();
int create_client_socket(const char *ip);
int send_message(int fd, const Message *msg);
int receive_message(int fd, Message *msg, size_t *received);

#endif