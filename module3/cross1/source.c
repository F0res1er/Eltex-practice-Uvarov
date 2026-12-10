#include "header.h"
#include <errno.h>
#include <netinet/ip.h>
#include <netinet/udp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

int create_socket(void)
{
    int sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_UDP);

    if (sockfd == -1) perror("socket");

    return sockfd;
}

int parse_port(const char *text, uint16_t *port)
{
    char *end;
    long value = strtol(text, &end, 10);

    if (end == text || *end != '\0' || value < 1 || value > 65535) return -1;

    *port = (uint16_t)value;
    return 0;
}

int send_message(int sockfd, const struct sockaddr_in *addr, uint16_t port, char type, const char *text)
{
    Message msg = {0};
    struct udphdr udp = {0};
    unsigned char buffer[sizeof(udp) + sizeof(msg)];
    msg.type = type;
    snprintf(msg.text, sizeof(msg.text), "%s", text);

    //UDP-заголовок + формирование буфера
    udp.source = htons(port);
    udp.dest = addr->sin_port;
    udp.len = htons(sizeof(buffer));
    udp.check = 0;
    memcpy(buffer, &udp, sizeof(udp));
    memcpy(buffer + sizeof(udp), &msg, sizeof(msg));

    if (sendto(sockfd, buffer, sizeof(buffer), 0, (const struct sockaddr *)addr, sizeof(*addr)) == -1)
    {
        perror("sendto");
        return -1;
    }

    return 0;
}

//1 - сообщение принято; 0 - пакет пропущен ; -1 - ошибка
int receive_message(int sockfd, uint16_t port, struct sockaddr_in *addr, Message *msg)
{
    unsigned char buffer[65535];
    struct iphdr ip;
    struct udphdr udp;
    ssize_t bytes = recvfrom(sockfd, buffer, sizeof(buffer), 0, NULL, NULL);

    if (bytes == -1)
    {
        if (errno == EINTR) return 0;

        perror("recvfrom");
        return -1;
    }

    if ((size_t)bytes < sizeof(ip)) return 0;

    //IP-заголовок
    memcpy(&ip, buffer, sizeof(ip));

    size_t ip_len = ip.ihl * 4;

    if (ip.version != 4 || ip.protocol != IPPROTO_UDP || ip_len < sizeof(ip) ||
        (size_t)bytes < ip_len + sizeof(udp)) return 0;

    //UDP-заголовок
    memcpy(&udp, buffer + ip_len, sizeof(udp));

    if (ntohs(udp.dest) != port || ntohs(udp.len) != sizeof(udp) + sizeof(*msg) ||
        (size_t)bytes < ip_len + ntohs(udp.len)) return 0;

    //Содержимое сообщения
    memcpy(msg, buffer + ip_len + sizeof(udp), sizeof(*msg));

    if (memchr(msg->text, '\0', sizeof(msg->text)) == NULL) return 0;

    *addr = (struct sockaddr_in){0};
    addr->sin_family = AF_INET;
    addr->sin_addr.s_addr = ip.saddr;
    addr->sin_port = udp.source;

    return 1;
}