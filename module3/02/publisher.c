#include "header.h"
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/msg.h>
#include <unistd.h>

int run_publisher(const char *topic)
{
    if (!valid_topic(topic)) 
    {
        fprintf(stderr, "Некорректная тема.\n");
        return 1;
    }

    int queue_id = open_queue(0);

    if (queue_id == -1) 
    {
        perror("Брокер недоступен");
        return 1;
    }

    char text[MAX_TEXT];
    char payload[MAX_PAYLOAD];

    snprintf(text, sizeof(text), "register,%ld", (long)getpid());

    if (send_text(queue_id, 1, text, 0) == -1) 
    {
        perror("msgsnd");
        return 1;
    }

    printf("Издатель запущен. Тема: %s\n", topic);
    printf("Введите сообщение (Ctrl+C для завершения):\n");

    struct pollfd input = {
        .fd = STDIN_FILENO, .events = POLLIN 
    };

    printf("> ");
    fflush(stdout);

    while (running) 
    {
        struct msqid_ds info;

        if (msgctl(queue_id, IPC_STAT, &info) == -1) 
        {
            fprintf(stderr, "Очередь недоступна.\n");
            break;
        }

        int ready = poll(&input, 1, 1000);

        if (ready == -1) 
        {
            if (errno == EINTR) continue;

            perror("poll");
            break;
        }

        if (ready == 0) continue;

        if (fgets(payload, sizeof(payload), stdin) == NULL) break;

        payload[strcspn(payload, "\n")] = '\0';

        if (payload[0] != '\0') 
        {
            snprintf(text, sizeof(text), "send,%ld,%s,%s", (long)getpid(), topic, payload);

            if (send_text(queue_id, 1, text, 0) == -1) 
            {
                perror("msgsnd");
                break;
            }
        }

        printf("> ");
        fflush(stdout);
    }

    snprintf(text, sizeof(text), "unregister,%ld", (long)getpid());
    send_text(queue_id, 1, text, IPC_NOWAIT);

    return 0;
}
