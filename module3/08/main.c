#include "header.h"

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;

static void stop_capture(int signum)
{
    (void)signum;
    running = 0;
}

int main(int argc, char *argv[])
{
    if (argc != 2 || (strcmp(argv[1], "chat") != 0 && strcmp(argv[1], "dns") != 0))
    {
        fprintf(stderr, "Usage: %s <chat|dns>\n", argv[0]);
        return EXIT_FAILURE;
    }

    uint16_t port = strcmp(argv[1], "chat") == 0 ? CHAT_PORT : DNS_PORT;
    struct sigaction sa = {0};

    sa.sa_handler = stop_capture;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1)
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    FILE *result = tmpfile();

    if (result == NULL)
    {
        perror("tmpfile");
        return EXIT_FAILURE;
    }

    int sockfd = create_socket();

    if (sockfd == -1)
    {
        fclose(result);
        return EXIT_FAILURE;
    }

    unsigned char buffer[BUFFER_SIZE];
    struct timespec start, now;
    unsigned int count = 0;
    int status = EXIT_SUCCESS;

    clock_gettime(CLOCK_MONOTONIC, &start);
    printf("Захват UDP, порт %u. Для завершения Ctrl+C.\n",
           (unsigned)port);

    while (running)
    {
        ssize_t bytes = recv(sockfd, buffer, sizeof(buffer), 0);

        if (bytes == -1)
        {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                continue;

            perror("recv");
            status = EXIT_FAILURE;
            break;
        }

        clock_gettime(CLOCK_MONOTONIC, &now);

        double elapsed = (now.tv_sec - start.tv_sec) + (now.tv_nsec - start.tv_nsec) / 1e9;
        int rc = analyze_packet(buffer, (size_t)bytes, port, elapsed, result);

        if (rc == -1)
        {
            perror("fprintf");
            status = EXIT_FAILURE;
            break;
        }

        count += rc;
    }

    close(sockfd);
    printf("\nЗахвачено UDP-сегментов: %u\n", count);
    printf("Time (s)    Source IP        Destination IP   SPort  DPort\n");
    rewind(result);
    char line[128];

    while (fgets(line, sizeof(line), result) != NULL)
        fputs(line, stdout);

    fclose(result);
    return status;
}