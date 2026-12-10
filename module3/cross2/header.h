#ifndef HEADER_H
#define HEADER_H

#include <sys/types.h>

typedef enum {
    CMD_SEND_TASK,
    CMD_GET_STATUS
} CommandType;

typedef enum {
    STATUS_AVAILABLE,
    STATUS_BUSY,
    STATUS_ACCEPTED
} ResponseType;

typedef struct {
    CommandType type;
    int timer;
} Command;

typedef struct {
    ResponseType type;
    int remaining;
} Response;

typedef struct Driver {
    pid_t pid;
    int command_fd;
    int response_fd;
    struct Driver *next;
} Driver;

pid_t create_driver(Driver **drivers);
Driver *find_driver(Driver *drivers, pid_t pid);
int request_driver(Driver *driver, Command command, Response *response);
void remove_finished_drivers(Driver **drivers);
void destroy_drivers(Driver *drivers);

#endif