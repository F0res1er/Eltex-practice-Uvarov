#include "header.h"
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <unistd.h>


static int read_data(int fd, void *data, size_t size)
{
    size_t total = 0;
    char *buffer = data;

    while (total < size)
    {
        ssize_t bytes = read(fd, buffer + total, size - total);

        if (bytes == -1)
        {
            if (errno == EINTR) continue;

            return -1;
        }

        if (bytes == 0)
        {
            if (total == 0) return 0;

            errno = EIO;
            return -1;
        }

        total += (size_t)bytes;
    }

    return 1;
}

static int write_data(int fd, const void *data, size_t size)
{
    ssize_t bytes;

    do {
        bytes = write(fd, data, size);
    } while (bytes == -1 && errno == EINTR);

    if (bytes == -1) return -1;

    if ((size_t)bytes != size)
    {
        errno = EIO;
        return -1;
    }

    return 0;
}


//Добавление дескриптора в epoll
static int add_epoll_fd(int epfd, int fd)
{
    struct epoll_event event = {0};
    event.events = EPOLLIN;
    event.data.fd = fd;
    return epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &event);
}


//Получение и обработка одной команды водителем
static int handle_command(int command_fd, int response_fd, int timer_fd)
{
    Command command;
    int result = read_data(command_fd, &command, sizeof(command));

    if (result <= 0) return result;

    //Оставшееся время работы таймера
    struct itimerspec timer = {0};

    if (timerfd_gettime(timer_fd, &timer) == -1) return -1;

    //Округляем оставшееся время вверх до секунд
    int remaining = (int)timer.it_value.tv_sec;

    if (timer.it_value.tv_nsec > 0) remaining++;

    Response response = {0};

    //Водитель уже выполняет задание
    if (remaining > 0)
    {
        response.type = STATUS_BUSY;
        response.remaining = remaining;
    }

    //Новое задание свободному водителю
    else if (command.type == CMD_SEND_TASK)
    {
        struct itimerspec task = {0};
        task.it_value.tv_sec = command.timer;

        if (timerfd_settime(timer_fd, 0, &task, NULL) == -1) return -1;

        response.type = STATUS_ACCEPTED;
    }

    //Водитель свободен (получена команда get_status)
    else
    {
        response.type = STATUS_AVAILABLE;
    }

    //Отправляем ответ опорному пункту
    if (write_data(response_fd, &response, sizeof(response)) == -1) return -1;

    return 1;
}

static int driver_loop(int command_fd, int response_fd)
{
    //Создается таймер
    int timer_fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK);

    if (timer_fd == -1)
    {
        perror("timerfd_create");
        return EXIT_FAILURE;
    }

    int epfd = epoll_create(2);

    if (epfd == -1)
    {
        perror("epoll_create");
        close(timer_fd);

        return EXIT_FAILURE;
    }

    //Канал команд и таймер добавляются в epoll
    if (add_epoll_fd(epfd, command_fd) == -1 ||
        add_epoll_fd(epfd, timer_fd) == -1)
    {
        perror("epoll_ctl");
        close(epfd);
        close(timer_fd);
        return EXIT_FAILURE;
    }

    struct epoll_event events[2];

    int running = 1;
    int status = EXIT_SUCCESS;

    while (running)
    {
        //Ожидается поступление команды или истечение таймера
        int ready = epoll_wait(epfd, events, 2, -1);

        if (ready == -1)
        {
            if (errno == EINTR) continue;

            perror("epoll_wait");
            status = EXIT_FAILURE;
            break;
        }

        // Обрабатываем только дескрипторы, для которых возникло событие
        for (int i = 0; i < ready && running; i++)
        {
            // Истекло время выполнения задания
            if (events[i].data.fd == timer_fd)
            {
                uint64_t expirations;

                if (read(timer_fd, &expirations, sizeof(expirations)) == -1)
                {
                    if (errno == EAGAIN || errno == EINTR) continue;

                    perror("read timerfd");
                    status = EXIT_FAILURE;
                    running = 0;
                }
            }

            //Поступила команда
            else if (events[i].data.fd == command_fd)
            {
                int result = handle_command(command_fd, response_fd, timer_fd);

                if (result == -1)
                {
                    perror("handle_command");
                    status = EXIT_FAILURE;
                }

                if (result <= 0) running = 0;
            }
        }
    }

    close(epfd);
    close(timer_fd);
    return status;
}

pid_t create_driver(Driver **drivers)
{
    Driver *driver = malloc(sizeof(*driver));

    if (driver == NULL)
    {
        perror("malloc");
        return -1;
    }

    int commands[2];
    int responses[2];

    if (pipe(commands) == -1)
    {
        perror("pipe");
        free(driver);
        return -1;
    }

    if (pipe(responses) == -1)
    {
        perror("pipe");
        close(commands[0]);
        close(commands[1]);
        free(driver);
        return -1;
    }

    pid_t pid = fork();

    if (pid == -1)
    {
        perror("fork");
        close(commands[0]);
        close(commands[1]);
        close(responses[0]);
        close(responses[1]);
        free(driver);
        return -1;
    }

    if (pid == 0)
    {
        signal(SIGINT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        close(commands[1]);
        close(responses[0]);

        for (Driver *item = *drivers; item != NULL; item = item->next)
        {
            close(item->command_fd);
            close(item->response_fd);
        }

        int status = driver_loop(commands[0], responses[1]);
        close(commands[0]);
        close(responses[1]);
        _exit(status);
    }

    close(commands[0]);
    close(responses[1]);
    driver->pid = pid;
    driver->command_fd = commands[1];
    driver->response_fd = responses[0];
    driver->next = *drivers;
    *drivers = driver;
    return pid;
}

Driver *find_driver(Driver *drivers, pid_t pid)
{
    for (Driver *item = drivers; item != NULL; item = item->next)
    {
        if (item->pid == pid) return item;
    }

    return NULL;
}

int request_driver(Driver *driver, Command command, Response *response)
{
    if (write_data(driver->command_fd, &command, sizeof(command)) == -1)
    {
        perror("write command");
        return -1;
    }

    int result = read_data(driver->response_fd, response, sizeof(*response));

    if (result == -1)
    {
        perror("read response");
        return -1;
    }

    if (result == 0)
    {
        fprintf(stderr, "Driver %d disconnected\n", (int)driver->pid);
        return -1;
    }

    return 0;
}

void remove_finished_drivers(Driver **drivers)
{
    while (*drivers != NULL)
    {
        Driver *driver = *drivers;

        if (waitpid(driver->pid, NULL, WNOHANG) == driver->pid)
        {
            *drivers = driver->next;
            close(driver->command_fd);
            close(driver->response_fd);
            free(driver);
        }
        else
        {
            drivers = &driver->next;
        }
    }
}

void destroy_drivers(Driver *drivers)
{
    for (Driver *item = drivers; item != NULL; item = item->next)
    {
        close(item->command_fd);
    }

    while (drivers != NULL)
    {
        Driver *next = drivers->next;
        close(drivers->response_fd);

        while (waitpid(drivers->pid, NULL, 0) == -1 && errno == EINTR);

        free(drivers);
        drivers = next;
    }
}