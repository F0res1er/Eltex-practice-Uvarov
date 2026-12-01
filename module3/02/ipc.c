#include "header.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>

#define PROJECT_ID 'B'

volatile sig_atomic_t running = 1;

static void handle_sigint(int signal_number)
{
    (void)signal_number;
    running = 0;
}

int install_signal_handler(void)
{
    struct sigaction action = {0};

    action.sa_handler = handle_sigint;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1) 
    {
        perror("sigaction");
        return -1;
    }

    return 0;
}

int open_queue(int create)
{
    key_t key = ftok(".", PROJECT_ID);

    if (key == -1) 
    {
        perror("ftok");
        return -1;
    }

    if (create) 
    {
        return msgget(key, IPC_CREAT | IPC_EXCL | 0600);
    }

    return msgget(key, 0);
}

int send_text(int queue_id, long type, const char *text, int flags)
{
    Message message;
    size_t length = strlen(text) + 1;

    if (length > sizeof(message.mtext)) 
    {
        errno = EMSGSIZE;
        return -1;
    }

    message.mtype = type;
    memcpy(message.mtext, text, length);

    return msgsnd(queue_id, &message, length, flags);
}

int valid_topic(const char *topic)
{
    return topic[0] != '\0' && strlen(topic) < MAX_TOPIC && strchr(topic, ',') == NULL;
}
