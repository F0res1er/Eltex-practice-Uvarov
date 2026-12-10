#include "header.h"
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;


static void stop_client(int signum)
{
    (void)signum;
    running = 0;
}


int main(int argc, char *argv[])
{
    uint16_t server_port;
    uint16_t client_port;
    struct sockaddr_in server = {0};
    server.sin_family = AF_INET;

    if (argc != 4 || inet_pton(AF_INET, argv[1], &server.sin_addr) != 1 ||
        parse_port(argv[2], &server_port) == -1 || parse_port(argv[3], &client_port) == -1 ||
        server_port == client_port)
    {
        fprintf(stderr, "Usage: %s <server_ip> <server_port> <client_port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    server.sin_port = htons(server_port);
    char text[TEXT_SIZE];
    int status = EXIT_SUCCESS;

    setvbuf(stdin, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);

    struct sigaction sa = {0};

    sa.sa_handler = stop_client;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1 || sigaction(SIGTERM, &sa, NULL) == -1)
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    int sockfd = create_socket();

    if (sockfd == -1) return EXIT_FAILURE;

    printf("Клиент запущен. Введите /exit чтобы выйти.\n");

    struct pollfd fds[2] = {
        { .fd = sockfd, .events = POLLIN },
        { .fd = STDIN_FILENO, .events = POLLIN }
    };

    while (running)
    {
        int ready = poll(fds, 2, 1000);

        if (ready == -1)
        {
            if (errno == EINTR) continue;

            perror("poll");
            status = EXIT_FAILURE;
            break;
        }

        if (!running) break;

        if (fds[0].revents & POLLIN)
        {
            Message msg;
            struct sockaddr_in addr;
            int result = receive_message(sockfd, client_port, &addr, &msg);

            if (result == -1)
            {
                status = EXIT_FAILURE;
                break;
            }

            if (result == 1 && msg.type == MSG_REPLY &&
                addr.sin_addr.s_addr == server.sin_addr.s_addr && addr.sin_port == server.sin_port)
            {
                printf("Сервер: %s\n", msg.text);
            }
        }

        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))
        {
            fprintf(stderr, "Ошибка сокета\n");
            status = EXIT_FAILURE;
            break;
        }

        if (fds[1].revents & (POLLIN | POLLHUP))
        {
            if (fgets(text, sizeof(text), stdin) == NULL || !running) break;

            char *newline = strchr(text, '\n');

            if (newline != NULL)
            {
                *newline = '\0';
            }

            else
            {
                int ch;
                while (running && (ch = getchar()) != '\n' && ch != EOF);
            }

            if (!running || strcmp(text, "/exit") == 0) break;

            if (text[0] != '\0' && send_message(sockfd, &server, client_port, MSG_TEXT, text) == -1)
            {
                status = EXIT_FAILURE;
                break;
            }
        }

        if (fds[1].revents & (POLLERR | POLLNVAL))
        {
            fprintf(stderr, "Ошибка ввода\n");
            status = EXIT_FAILURE;
            break;
        }
    }

    if (send_message(sockfd, &server, client_port, MSG_LEAVE, "") == -1)
    {
        status = EXIT_FAILURE;
    }

    close(sockfd);
    printf("Отключён\n");
    return status;
}