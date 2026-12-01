#include "header.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void add_subscription(Subscription **list, pid_t pid, const char *topic)
{
    for (Subscription *item = *list; item != NULL; item = item->next) 
    {
        if (item->pid == pid && strcmp(item->topic, topic) == 0) return;
    }

    Subscription *item = malloc(sizeof(*item));

    if (item == NULL) 
    {
        perror("malloc");
        return;
    }

    item->pid = pid;
    strcpy(item->topic, topic);
    item->next = *list;
    *list = item;
}

void remove_subscription(Subscription **list, pid_t pid, const char *topic)
{
    while (*list != NULL) 
    {
        Subscription *item = *list;

        if (item->pid == pid && strcmp(item->topic, topic) == 0) 
        {
            *list = item->next;
            free(item);
            return;
        }

        list = &item->next;
    }
}

void add_publisher(Publisher **list, pid_t pid)
{
    for (Publisher *item = *list; item != NULL; item = item->next) 
    {
        if (item->pid == pid) return;
    }

    Publisher *item = malloc(sizeof(*item));

    if (item == NULL) 
    {
        perror("malloc");
        return;
    }

    item->pid = pid;
    item->next = *list;
    *list = item;
}

void remove_publisher(Publisher **list, pid_t pid)
{
    while (*list != NULL) 
    {
        Publisher *item = *list;

        if (item->pid == pid) 
        {
            *list = item->next;
            free(item);
            return;
        }

        list = &item->next;
    }
}

void notify_and_free(Subscription *subscriptions, Publisher *publishers)
{
    while (subscriptions != NULL) 
    {
        Subscription *next = subscriptions->next;

        kill(subscriptions->pid, SIGINT);
        free(subscriptions);

        subscriptions = next;
    }

    while (publishers != NULL) 
    {
        Publisher *next = publishers->next;

        kill(publishers->pid, SIGINT);
        free(publishers);

        publishers = next;
    }
}
