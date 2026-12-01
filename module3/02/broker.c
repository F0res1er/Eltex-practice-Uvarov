#include "header.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/msg.h>
#include <unistd.h>

#define SHUTDOWN_TIMEOUT 3

static void process_message(int queue_id, const char *text, Subscription **subscriptions, Publisher **publishers)
{
    long pid;
    char topic[MAX_TOPIC];
    char payload[MAX_PAYLOAD];

    printf("%s\n", text);
    fflush(stdout);

    if (strncmp(text, "register,", 9) == 0 && sscanf(text, "register,%ld", &pid) == 1) 
    {
        if (pid > 1) 
        {
            add_publisher(publishers, (pid_t)pid);
        }
    }

    else if (strncmp(text, "unregister,", 11) == 0 && sscanf(text, "unregister,%ld", &pid) == 1) 
    {
        if (pid > 1) 
        {
            remove_publisher(publishers, (pid_t)pid);
        }
    }

    else if (strncmp(text, "subscribe,", 10) == 0 && sscanf(text, "subscribe,%ld,%63[^,]", &pid, topic) == 2) 
    {
        if (pid > 1) 
        {
            add_subscription(subscriptions, (pid_t)pid, topic);
        }
    }

    else if (strncmp(text, "unsubscribe,", 12) == 0 && sscanf(text, "unsubscribe,%ld,%63[^,]", &pid, topic) == 2) 
    {
        if (pid > 1) 
        {
            remove_subscription(subscriptions, (pid_t)pid, topic);
        }
    }

    else if (strncmp(text, "send,", 5) == 0 && sscanf(text, "send,%ld,%63[^,],%255[^\n]", &pid, topic, payload) == 3) 
    {
        if (pid <= 1) 
        {
            return;
        }

        add_publisher(publishers, (pid_t)pid);

        for (Subscription *item = *subscriptions; item != NULL && running; item = item->next) 
        {
            if (strcmp(item->topic, topic) == 0) 
            {
                if (send_text(queue_id, item->pid, text, 0) == -1 && errno != EINTR) 
                {
                    perror("msgsnd");
                }
            }
        }
    }
}

int run_broker(void)
{
    int queue_id = open_queue(1);

    if (queue_id == -1) 
    {
        if (errno == EEXIST) 
        {
            fprintf(stderr, "Брокер уже запущен.\n");
        } 
        
        else 
        {
            perror("msgget");
        }
        return 1;
    }

    printf("Брокер. PID: %ld\n", (long)getpid());
    fflush(stdout);

    Subscription *subscriptions = NULL;
    Publisher *publishers = NULL;
    Message message;

    while (running) 
    {
        ssize_t size = msgrcv(queue_id, &message, sizeof(message.mtext), 1, 0);

        if (size == -1) 
        {
            if (errno == EINTR) continue;

            perror("msgrcv");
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

        process_message(queue_id, message.mtext, &subscriptions, &publishers);
    }

    notify_and_free(subscriptions, publishers);

    for (int i = 0; i < SHUTDOWN_TIMEOUT; i++) 
    {
        struct msqid_ds info;

        if (msgctl(queue_id, IPC_STAT, &info) == -1 || info.msg_qnum == 0) 
        {
            break;
        }

        sleep(1);
    }

    if (msgctl(queue_id, IPC_RMID, NULL) == -1) 
    {
        perror("msgctl");
        return 1;
    }

    printf("Брокер завершил работу\n");
    return 0;
}