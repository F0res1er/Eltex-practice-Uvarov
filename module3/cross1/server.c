#include "header.h"
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;


typedef struct Client {
    struct sockaddr_in addr;
    unsigned long count;
    struct Client *next;
} Client;


static void stop_server(int signum)
{
    (void)signum;
    running = 0;
}

static Client *get_client(Client **head, const struct sockaddr_in *addr)
{
    Client *client = *head;

    while (client != NULL)
    {
        if (client->addr.sin_addr.s_addr == addr->sin_addr.s_addr &&
            client->addr.sin_port == addr->sin_port) return client;

        client = client->next;
    }

    client = malloc(sizeof(*client));

    if (client == NULL) return NULL;

    client->addr = *addr;
    client->count = 0;
    client->next = *head;
    *head = client;
    return client;
}

static void remove_client(Client **head, const struct sockaddr_in *addr)
{
    while (*head != NULL)
    {
        Client *client = *head;

        if (client->addr.sin_addr.s_addr == addr->sin_addr.s_addr &&
            client->addr.sin_port == addr->sin_port)
        {
            *head = client->next;
            free(client);
            return;
        }

        head = &client->next;
    }
}

static void free_clients(Client *head)
{
    while (head != NULL)
    {
        Client *client = head;
        head = head->next;
        free(client);
    }
}


int main(int argc, char *argv[])
{
    uint16_t port;
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;

    if (argc != 3 || inet_pton(AF_INET, argv[1], &addr.sin_addr) != 1 ||
        parse_port(argv[2], &port) == -1)
    {
        fprintf(stderr, "Usage: %s <server_ip> <server_port>\n", argv[0]);

        return EXIT_FAILURE;
    }

    int status = EXIT_SUCCESS;
    Client *head = NULL;

    setvbuf(stdout, NULL, _IOLBF, 0);
    
    struct sigaction sa = {0};
    sa.sa_handler = stop_server;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1 || sigaction(SIGTERM, &sa, NULL) == -1)
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    int sockfd = create_socket();

    if (sockfd == -1) return EXIT_FAILURE;

    if (bind(sockfd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("bind");
        close(sockfd);
        return EXIT_FAILURE;
    }

    printf("Сервер запущен: %s:%u\n", argv[1], (unsigned)port);

    struct pollfd fds = {
        .fd = sockfd, .events = POLLIN
    };

    while (running)
    {
        int ready = poll(&fds, 1, 1000);

        if (ready == -1)
        {
            if (errno == EINTR) continue;

            perror("poll");
            status = EXIT_FAILURE;
            break;
        }

        if (!running) break;

        if (fds.revents & (POLLERR | POLLHUP | POLLNVAL))
        {
            fprintf(stderr, "Ошибка сокета\n");
            status = EXIT_FAILURE;
            break;
        }

        if (!(fds.revents & POLLIN)) continue;

        Message msg;
        struct sockaddr_in client_addr;
        int result = receive_message(sockfd, port, &client_addr, &msg);

        if (result == -1)
        {
            status = EXIT_FAILURE;
            break;
        }

        if (result == 0) continue;

        switch (msg.type) {
        case MSG_TEXT: {
            if (strlen(msg.text) >= TEXT_SIZE) break;

            Client *client = get_client(&head, &client_addr);

            if (client == NULL)
            {
                perror("malloc");
                status = EXIT_FAILURE;
                running = 0;
                break;
            }

            char text[REPLY_SIZE];
            client->count++;
            snprintf(text, sizeof(text), "%.*s %lu", TEXT_SIZE - 1, msg.text, client->count);
            printf("%s:%u -> %s\n", inet_ntoa(client_addr.sin_addr), (unsigned)ntohs(client_addr.sin_port), text);

            if (send_message(sockfd, &client_addr, port, MSG_REPLY, text) == -1)
            {
                status = EXIT_FAILURE;
                running = 0;
            }

            break;
        }

        case MSG_LEAVE:
            remove_client(&head, &client_addr);
            printf("Клиент %s:%u отключён\n", inet_ntoa(client_addr.sin_addr), (unsigned)ntohs(client_addr.sin_port));
            break;
        }
    }

    free_clients(head);
    close(sockfd);

    printf("Сервер остановлен\n");

    return status;
}