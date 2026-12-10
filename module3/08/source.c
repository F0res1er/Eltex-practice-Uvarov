#include "header.h"
#include <arpa/inet.h>
#include <netinet/ip.h>
#include <netinet/udp.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int create_socket(void)
{
    int sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_UDP);

    if (sockfd == -1)
    {
        perror("socket");
        return -1;
    }

    struct timeval timeout = { .tv_sec = 1 };

    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == -1)
    {
        perror("setsockopt");
        close(sockfd);
        return -1;
    }

    return sockfd;
}

int analyze_packet(const unsigned char *buffer, size_t length, uint16_t port, double elapsed, FILE *result)
{
    struct iphdr ip;
    struct udphdr udp;

    if (length < sizeof(ip))
        return 0;

    //IP-заголовок
    memcpy(&ip, buffer, sizeof(ip));

    size_t ip_length = ip.ihl * 4;

    if (ip_length < sizeof(ip) || length < ip_length + sizeof(udp))
        return 0;

    //UDP-заголовок
    memcpy(&udp, buffer + ip_length, sizeof(udp));

    uint16_t src_port = ntohs(udp.source);
    uint16_t dst_port = ntohs(udp.dest);

    // Фильтрация по порту
    if (src_port != port && dst_port != port)
        return 0;

    char src_ip[INET_ADDRSTRLEN];
    char dst_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &ip.saddr, src_ip, sizeof(src_ip));
    inet_ntop(AF_INET, &ip.daddr, dst_ip, sizeof(dst_ip));

    if (fprintf(result, "%10.6f  %-15s  %-15s  %5u  %5u\n",
                elapsed, src_ip, dst_ip,
                (unsigned)src_port, (unsigned)dst_port) < 0)
        return -1;

    return 1;
}