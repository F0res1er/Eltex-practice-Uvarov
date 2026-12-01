#include "header.h"
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

volatile sig_atomic_t running = 1;

//Функция обработки сигнала
static void stop_chat(int signum)
{
    (void)signum;
    running = 0;
}

//Обработчик сигнала
int setup_signals()
{
    struct sigaction sa = {0};
    sa.sa_handler = stop_chat;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1 || sigaction(SIGTERM, &sa, NULL) == -1)
        return -1;

    sa.sa_handler = SIG_IGN;
    return sigaction(SIGPIPE, &sa, NULL);
}

//Создание серверного сокета
int create_server_socket()
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    
    if (fd == -1) return -1;

    int option = 1;
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR,
                   &option, sizeof(option)) == -1 ||
        bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1 ||
        listen(fd, MAX_CLIENTS) == -1)
    {
        close(fd);
        return -1;
    }

    return fd;
}

//Создание клиентского сокета
int create_client_socket(const char *ip)
{
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);

    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1)
    {
        errno = EINVAL;
        return -1;
    }

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) return -1;

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        close(fd);
        return -1;
    }

    return fd;
}

//Отправка сообщений (send может отправить не все байты, поэтому цикл)
int send_message(int fd, const Message *msg)
{
    size_t sent = 0;

    while (sent < sizeof(*msg))
    {
        ssize_t n = send(fd, (const char *)msg + sent, sizeof(*msg) - sent, 0);
        
        if (n < 0 && errno == EINTR && running) continue;
        
        if (n <= 0) return -1;
        
        sent += (size_t)n;
    }
    return 0;
}

//Приём сообщений (1 — сообщение получено, 0 — получено не полностью), не нарушая обработку сообщений от других клиентов
int receive_message(int fd, Message *msg, size_t *received)
{
    ssize_t n = recv(fd, (char *)msg + *received, sizeof(*msg) - *received, MSG_DONTWAIT);

    if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
        return 0;

    if (n <= 0) return -1;

    *received += (size_t)n;

    if (*received < sizeof(*msg)) return 0;

    *received = 0;
    return 1;
}