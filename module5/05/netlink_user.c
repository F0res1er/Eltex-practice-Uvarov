#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <linux/netlink.h>

#define NETLINK_USER 31
#define NETLINK_MSG NLMSG_MIN_TYPE
#define MAX_PAYLOAD 1024

int main(void)
{
    const char request[] = "Hello";
    struct sockaddr_nl src_addr = {0}, dest_addr = {0};
    struct nlmsghdr *nlh = NULL;
    struct iovec iov;
    struct msghdr msg = {0};
    struct timeval timeout = {.tv_sec = 3, .tv_usec = 0};
    int sock_fd;
    ssize_t received;

    sock_fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_USER);
    
    if (sock_fd < 0) 
    {
        perror("socket");
        return EXIT_FAILURE;
    }

    src_addr.nl_family = AF_NETLINK;
    src_addr.nl_pid = (unsigned int)getpid();

    if (bind(sock_fd, (struct sockaddr *)&src_addr, sizeof(src_addr)) < 0) 
    {
        perror("bind");
        free(nlh);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    if (setsockopt(sock_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) 
    {
        perror("setsockopt");
        free(nlh);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    dest_addr.nl_family = AF_NETLINK;
    dest_addr.nl_pid = 0;

    nlh = calloc(1, NLMSG_SPACE(MAX_PAYLOAD));
    
    if (!nlh) 
    {
        perror("calloc");
        free(nlh);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    nlh->nlmsg_len = NLMSG_LENGTH(sizeof(request));
    nlh->nlmsg_pid = src_addr.nl_pid;
    nlh->nlmsg_type = NETLINK_MSG;
    nlh->nlmsg_flags = NLM_F_REQUEST;
    nlh->nlmsg_seq = 1;

    memcpy(NLMSG_DATA(nlh), request, sizeof(request));

    iov.iov_base = nlh;
    iov.iov_len = NLMSG_SPACE(sizeof(request));

    msg.msg_name = &dest_addr;
    msg.msg_namelen = sizeof(dest_addr);
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    printf("Сообщение летит в ядро: %s\n", request);
    
    if (sendmsg(sock_fd, &msg, 0) < 0) 
    {
        perror("sendmsg");
        free(nlh);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    iov.iov_len = NLMSG_SPACE(MAX_PAYLOAD);
    msg.msg_namelen = sizeof(dest_addr);

    printf("Ожидается ответ\n");
    received = recvmsg(sock_fd, &msg, 0);
    
    if (received < 0) 
    {
        perror("recvmsg");
        free(nlh);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    if ((msg.msg_flags & MSG_TRUNC) ||
        msg.msg_namelen < sizeof(dest_addr) ||
        dest_addr.nl_family != AF_NETLINK ||
        dest_addr.nl_pid != 0 ||
        !NLMSG_OK(nlh, (size_t)received) ||
        nlh->nlmsg_type != NETLINK_MSG ||
        nlh->nlmsg_seq != 1) {
        fprintf(stderr, "Некорректный Netlink ответ\n");
        free(nlh);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    printf("Получено сообщение: %.*s\n", (int)NLMSG_PAYLOAD(nlh, 0), (char *)NLMSG_DATA(nlh));
    free(nlh);
    close(sock_fd);
    return EXIT_SUCCESS;
}