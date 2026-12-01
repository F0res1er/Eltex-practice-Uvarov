#include "header.h"
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct {
    int fd;
    char name[NAME_SIZE];
    Message input;
    size_t received;
} Client;

static Client clients[MAX_CLIENTS];
static fd_set master;
static int maxfd;

// Рассылка сообщения всем зарегистрированным клиентам, кроме отправителя
static void broadcast(int sender, const Message *msg)
{
    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        if (i != sender && clients[i].fd != -1 && clients[i].name[0])
        {
            if (send_message(clients[i].fd, msg) == -1)
                shutdown(clients[i].fd, SHUT_RDWR);
        }
    }
}

//Отключение клиента
static void disconnect_client(int i)
{
    Client *c = &clients[i];
    FD_CLR(c->fd, &master);
    close(c->fd);
    c->fd = -1;

    if (c->name[0])
    {
        Message msg = {
            .type = MSG_LEAVE,
            .sender = (uint8_t)i
        };

        memcpy(msg.name, c->name, NAME_SIZE);
        broadcast(i, &msg);
        printf("[CHAT] %s покинул чат\n", c->name);
    }
}

//Подключение клиента
static void accept_client(int listener)
{
    int fd = accept(listener, NULL, NULL);

    if (fd == -1) return;

    struct timeval timeout = { .tv_sec = 2 };

    if (fd < FD_SETSIZE && setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0)
    {
        for (int i = 0; i < MAX_CLIENTS; i++)
        {
            if (clients[i].fd == -1)
            {
                clients[i] = (Client){ .fd = fd };
                FD_SET(fd, &master);
                if (fd > maxfd) maxfd = fd;
                return;
            }
        }
    }

    close(fd);
}

//Обработка полного сообщения от клиента сервером
static void process_message(int i)
{
    Client *c = &clients[i];
    Message *msg = &c->input;
    msg->name[NAME_SIZE - 1] = '\0';

    if (!c->name[0])
    {
        if (msg->type != MSG_JOIN || !msg->name[0])
        {
            disconnect_client(i);
            return;
        }

        memcpy(c->name, msg->name, NAME_SIZE);
        printf("[CHAT] %s присоединился к чату\n", c->name);
    }
    
    else if (msg->type == MSG_LEAVE || msg->type < MSG_TEXT ||
             msg->type > MSG_FILE_END || ntohs(msg->size) > TEXT_SIZE)
    {
        disconnect_client(i);
        return;
    }

    msg->sender = (uint8_t)i;
    memcpy(msg->name, c->name, NAME_SIZE);
    broadcast(i, msg);
}

//Основная работа сервера
int main()
{
    if (setup_signals() == -1)
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    int listener = create_server_socket();

    if (listener == -1)
    {
        perror("server socket");
        return EXIT_FAILURE;
    }

    if (listener >= FD_SETSIZE)
    {
        close(listener);
        return EXIT_FAILURE;
    }

    for (int i = 0; i < MAX_CLIENTS; i++)
        clients[i].fd = -1;

    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("Сервер запущен. Порт: %d\n", PORT);

    fd_set read_fds;

    FD_ZERO(&master);
    FD_SET(listener, &master);
    maxfd = listener;
    int status = EXIT_SUCCESS;

    while (running)
    {
        read_fds = master;
        struct timeval timeout = { .tv_sec = 1 };

        if (select(maxfd + 1, &read_fds, NULL, NULL, &timeout) == -1)
        {
            if (errno == EINTR) continue;

            perror("select");
            status = EXIT_FAILURE;
            break;
        }

        if (!running) break;

        for (int i = 0; i < MAX_CLIENTS; i++)
        {
            Client *c = &clients[i];

            if (c->fd == -1 || !FD_ISSET(c->fd, &read_fds)) continue;

            int result = receive_message(c->fd, &c->input, &c->received);

            if (result == -1)
                disconnect_client(i);
            else if (result == 1)
                process_message(i);
        }

        if (FD_ISSET(listener, &read_fds))
            accept_client(listener);
    }

    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        if (clients[i].fd != -1)
            close(clients[i].fd);
    }

    close(listener);
    printf("Сервер остановлен\n");
    return status;
}