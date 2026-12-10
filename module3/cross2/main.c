#include "header.h"

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t running = 1;


static void stop_cli(int signum)
{
    (void)signum;
    running = 0;
}

//Проверка и преобразование строки в число
static int parse_number(const char *text, int *number)
{
    if (text == NULL) return -1;

    char *end;
    errno = 0;

    long value = strtol(text, &end, 10);

    if (errno != 0 || end == text || *end != '\0' || value <= 0 || value > INT_MAX) return -1;

    *number = (int)value;

    return 0;
}

static void print_response(Driver *driver, Command command)
{
    Response response;

    if (request_driver(driver, command, &response) == -1) return;

    printf("PID %d: ", (int)driver->pid);

    switch (response.type)
    {
    case STATUS_AVAILABLE:
        printf("Available\n");
        break;

    case STATUS_BUSY:
        printf("Busy %d\n", response.remaining);
        break;

    case STATUS_ACCEPTED:
        printf("Task accepted\n");
        break;
    }
}

static void process_command(char *line, Driver **drivers)
{
    const char *delim = " \t\r\n";

    char *name = strtok(line, delim);
    char *arg1 = strtok(NULL, delim);
    char *arg2 = strtok(NULL, delim);
    char *extra = strtok(NULL, delim);

    if (name == NULL) return;

    // Создание водителя
    if (strcmp(name, "create_driver") == 0 && arg1 == NULL)
    {
        pid_t pid = create_driver(drivers);

        if (pid != -1) printf("Driver created: PID %d\n", (int)pid);

        return;
    }

    // Получение статусов всех водителей
    if (strcmp(name, "get_drivers") == 0 && arg1 == NULL)
    {
        if (*drivers == NULL) printf("No drivers\n");

        Command command = { .type = CMD_GET_STATUS };

        for (Driver *driver = *drivers; driver != NULL; driver = driver->next)
        {
            print_response(driver, command);
        }

        return;
    }

    int pid;
    Command command = {0};

    // Назначение задания
    if (strcmp(name, "send_task") == 0 && extra == NULL &&
        parse_number(arg1, &pid) == 0 &&
        parse_number(arg2, &command.timer) == 0)
    {
        command.type = CMD_SEND_TASK;
    }

    //Получение статуса конкретного водителя
    else if (strcmp(name, "get_status") == 0 && arg2 == NULL && parse_number(arg1, &pid) == 0)
    {
        command.type = CMD_GET_STATUS;
    }

    else
    {
        fprintf(stderr, "Invalid command or arguments\n");
        return;
    }

    Driver *driver = find_driver(*drivers, (pid_t)pid);

    if (driver == NULL)
    {
        fprintf(stderr, "Driver %d not found\n", pid);
        return;
    }

    print_response(driver, command);
}


int main()
{
    Driver *drivers = NULL;
    char *line = NULL;
    size_t size = 0;
    struct sigaction sa = {0};
    sa.sa_handler = stop_cli;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1 ||
        sigaction(SIGTERM, &sa, NULL) == -1 ||
        signal(SIGPIPE, SIG_IGN) == SIG_ERR)
    {
        perror("signal");
        return EXIT_FAILURE;
    }

    printf("Commands:\n"
           "  create_driver\n"
           "  send_task <pid> <task_timer>\n"
           "  get_status <pid>\n"
           "  get_drivers\n"
           "Ctrl+D or Ctrl+C to exit\n");

    while (running)
    {
        printf("taxi> ");
        fflush(stdout);

        if (getline(&line, &size, stdin) == -1 || !running) break;

        remove_finished_drivers(&drivers);
        process_command(line, &drivers);
    }

    free(line);
    destroy_drivers(drivers);
    printf("\nCLI stopped\n");
    return EXIT_SUCCESS;
}