#ifndef HEADER_H
#define HEADER_H

#include <netinet/in.h>

#define PORT 51000
#define NAME_SIZE 32
#define TEXT_SIZE 512

enum MessageType {
    MSG_JOIN = 1,
    MSG_TEXT,
    MSG_LEAVE
};

typedef struct {
    char type;
    char name[NAME_SIZE];
    char text[TEXT_SIZE];
} Message;

int create_socket();

int send_message(int sockfd, const struct sockaddr_in *addr, char type, const char *name, const char *text);

int receive_message(int sockfd, const char *name);

#endif