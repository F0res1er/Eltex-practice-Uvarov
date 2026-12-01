#include "header.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/msg.h>
#include <unistd.h>

int run_subscriber(int topic_count, char *topics[])
{
    for (int i = 0; i < topic_count; i++) 
    {
        if (!valid_topic(topics[i])) 
        {
            fprintf(stderr, "Некорректная тема: %s\n", topics[i]);
            return 1;
        }
    }

    int queue_id = open_queue(0);

    if (queue_id == -1) 
    {
        perror("Брокер недоступен");
        return 1;
    }

    char text[MAX_TEXT];

    for (int i = 0; i < topic_count; i++) 
    {
        snprintf(text, sizeof(text), "subscribe,%ld,%s", (long)getpid(), topics[i]);

        if (send_text(queue_id, 1, text, 0) == -1) 
        {
            perror("msgsnd");
            return 1;
        }
    }

    printf("Подписчик. PID: %ld\n", (long)getpid());
    fflush(stdout);

    Message message;

    while (running) 
    {
        ssize_t size = msgrcv(queue_id, &message, sizeof(message.mtext), (long)getpid(), 0);

        if (size == -1) 
        {
            if (errno == EINTR) continue;

            if (errno != EIDRM && errno != EINVAL) 
            {
                perror("msgrcv");
            }

            break;
        }

        if (size == sizeof(message.mtext)) 
        {
            message.mtext[size - 1] = '\0';
        } 
        
        else 
        {
            message.mtext[size] = '\0';
        }

        printf("%s\n", message.mtext);
        fflush(stdout);
    }

    for (int i = 0; i < topic_count; i++) 
    {
        snprintf(text, sizeof(text), "unsubscribe,%ld,%s", (long)getpid(), topics[i]);

        send_text(queue_id, 1, text, IPC_NOWAIT);
    }

    return 0;
}