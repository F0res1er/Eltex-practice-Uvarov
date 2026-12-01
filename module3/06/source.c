#include "header.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

// Создание и настройка UDP-сокета
int create_socket()
{
    int sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    if (sockfd == -1) 
    {
        perror("socket");
        return -1;
    }

    int option = 1;

    // Разрешаем использование одного порта несколькими клиентами
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option)) == -1) 
    {
        perror("SO_REUSEADDR");
        close(sockfd);
        return -1;
    }

    // Разрешаем широковещательную рассылку
    if (setsockopt(sockfd, SOL_SOCKET, SO_BROADCAST, &option, sizeof(option)) == -1) 
    {
        perror("SO_BROADCAST");
        close(sockfd);
        return -1;
    }

    //Локальный адрес сокета
    struct sockaddr_in addr = {0};

    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    // Привязка сокета к порту
    if (bind(sockfd, (struct sockaddr *)&addr, sizeof(addr)) == -1) 
    {
        perror("bind");
        close(sockfd);
        return -1;
    }

    return sockfd;
}


// Отправка сообщения
int send_message(int sockfd, const struct sockaddr_in *addr, char type, const char *name, const char *text)
{
    Message msg = {0};

    msg.type = type;

    snprintf(msg.name, sizeof(msg.name), "%s", name);
    snprintf(msg.text, sizeof(msg.text), "%s", text);

    if (sendto(sockfd, &msg, sizeof(msg), 0, (const struct sockaddr *)addr, sizeof(*addr)) == -1) 
    {
        perror("sendto");
        return -1;
    }

    return 0;
}


// Получение и обработка сообщения
int receive_message(int sockfd, const char *name)
{
    Message msg;

    ssize_t bytes = recvfrom(sockfd, &msg, sizeof(msg), 0, NULL, NULL);

    if (bytes == -1) 
    {
        if (errno == EINTR) return 0;

        perror("recvfrom");
        return -1;
    }

    if (bytes != (ssize_t)sizeof(msg)) return 0;

    msg.name[NAME_SIZE - 1] = '\0';
    msg.text[TEXT_SIZE - 1] = '\0';

    if (strcmp(msg.name, name) == 0) return 0;

    switch (msg.type) {
    case MSG_JOIN:
        printf("[CHAT] %s присоединился к чату\n", msg.name);
        break;

    case MSG_TEXT:
        printf("%s: %s\n", msg.name, msg.text);
        break;

    case MSG_LEAVE:
        printf("[CHAT] %s покинул чат\n", msg.name);
        break;
    }

    return 0;
}