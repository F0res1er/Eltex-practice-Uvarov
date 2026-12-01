#include "header.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
//#include <arpa/inet.h>

static volatile sig_atomic_t running = 1;


static void stop_chat(int signum)
{
    (void)signum;
    running = 0;
}


int main(int argc, char *argv[])
{
    if (argc != 2 || argv[1][0] == '\0' || strlen(argv[1]) >= NAME_SIZE) 
    {
        fprintf(stderr, "Usage: %s <name>\n", argv[0]);

        return EXIT_FAILURE;
    }

    const char *name = argv[1];
    char text[TEXT_SIZE];

    int status = EXIT_SUCCESS;

    //вот енто для poll надо
    setvbuf(stdin, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);

    struct sigaction sa = {0};

    sa.sa_handler = stop_chat;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1 || sigaction(SIGTERM, &sa, NULL) == -1) 
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    // Создаем UDP-сокет
    int sockfd = create_socket();

    if (sockfd == -1) return EXIT_FAILURE;

    struct sockaddr_in broadcast = {0};

    broadcast.sin_family = AF_INET;
    broadcast.sin_port = htons(PORT);
    broadcast.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    //broadcast.sin_addr.s_addr = inet_addr("192.168.100.255");

    if (send_message(sockfd, &broadcast, MSG_JOIN, name, "") == -1) 
    {
        close(sockfd);
        return EXIT_FAILURE;
    }

    printf("Подключён как %s. Введите /exit чтобы выйти.\n", name);

    // Дескрипторы для мультиплексирования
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

        // Проверяем наличие входящих сообщений
        if (fds[0].revents & POLLIN) 
        {
            if (receive_message(sockfd, name) == -1) 
            {
                status = EXIT_FAILURE;
                break;
            }
        }

        // Проверяем ошибки сокета
        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) 
        {
            fprintf(stderr, "Ошибка сокета\n");
            status = EXIT_FAILURE;
            break;
        }

        // Проверяем наличие данных с клавиатуры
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
                while ((ch = getchar()) != '\n' && ch != EOF);
            }

            if (!running || strcmp(text, "/exit") == 0) break;

            if (text[0] != '\0' && send_message(sockfd, &broadcast, MSG_TEXT, name, text) == -1) 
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

    // Уведомляем остальных клиентов об отключении
    if (send_message(sockfd, &broadcast, MSG_LEAVE, name, "") == -1) 
    {
        status = EXIT_FAILURE;
    }

    close(sockfd);
    printf("Отключён\n");
    return status;
}