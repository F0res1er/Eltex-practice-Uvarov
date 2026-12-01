#ifndef HEADER_H
#define HEADER_H

#include <signal.h>
#include <sys/types.h>

#define MAX_TOPIC 64
#define MAX_PAYLOAD 256
#define MAX_TEXT 512

typedef struct {
    long mtype;
    char mtext[MAX_TEXT];
} Message;

typedef struct Subscription {
    pid_t pid;
    char topic[MAX_TOPIC];
    struct Subscription *next;
} Subscription;

typedef struct Publisher {
    pid_t pid;
    struct Publisher *next;
} Publisher;

extern volatile sig_atomic_t running;

int install_signal_handler();
int open_queue(int create);
int send_text(int queue_id, long type, const char *text, int flags);
int valid_topic(const char *topic);
void add_subscription(Subscription **list, pid_t pid, const char *topic);
void remove_subscription(Subscription **list, pid_t pid, const char *topic);
void add_publisher(Publisher **list, pid_t pid);
void remove_publisher(Publisher **list, pid_t pid);
void notify_and_free(Subscription *subscriptions, Publisher *publishers);
int run_broker();
int run_publisher(const char *topic);
int run_subscriber(int topic_count, char *topics[]);

#endif
