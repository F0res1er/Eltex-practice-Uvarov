#ifndef HEADER_H
#define HEADER_H

#include <netinet/in.h>
#include <stdint.h>

#define TEXT_SIZE 512
#define REPLY_SIZE (TEXT_SIZE + 32)

enum MessageType {
    MSG_TEXT = 1,
    MSG_REPLY,
    MSG_LEAVE
};

typedef struct {
    char type;
    char text[REPLY_SIZE];
} Message;

int create_socket();
int parse_port(const char *text, uint16_t *port);
int send_message(int sockfd, const struct sockaddr_in *addr, uint16_t port, char type, const char *text);
int receive_message(int sockfd, uint16_t port, struct sockaddr_in *addr, Message *msg);

#endif