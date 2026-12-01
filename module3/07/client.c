#include "header.h"
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    FILE *file;
    char path[TEXT_SIZE];
} Download;

static Download downloads[MAX_CLIENTS];

static void cancel_download(Download *d)
{
    if (d->file == NULL) return;

    fclose(d->file);
    unlink(d->path);
    d->file = NULL;
}

// Обработка входящих сообщений клиентом
static void process_message(Message *msg)
{
    if (msg->sender >= MAX_CLIENTS) return;

    Download *d = &downloads[msg->sender];
    msg->name[NAME_SIZE - 1] = '\0';

    switch (msg->type)
    {
    case MSG_JOIN:
        printf("[CHAT] %s присоединился к чату\n", msg->name);
        break;

    case MSG_TEXT:
        msg->text[TEXT_SIZE - 1] = '\0';
        printf("%s: %s\n", msg->name, msg->text);
        break;

    case MSG_LEAVE:
        cancel_download(d);
        printf("[CHAT] %s покинул чат\n", msg->name);
        break;

    case MSG_FILE_START:
    {
        cancel_download(d);
        msg->text[TEXT_SIZE - 1] = '\0';

        if (!msg->text[0] || strchr(msg->text, '/')) break;

        snprintf(d->path, sizeof(d->path), "received_%.230s_XXXXXX", msg->text);

        int fd = mkstemp(d->path);

        if (fd == -1) 
        { 
            perror("mkstemp"); 
            break; 
        }

        d->file = fdopen(fd, "wb");

        if (!d->file)
        {
            close(fd);
            unlink(d->path);
            perror("fdopen");
            break;
        }

        printf("[FILE] %s отправляет %s\n", msg->name, msg->text);
        break;
    }

    case MSG_FILE_DATA:
    {
        size_t n = ntohs(msg->size);

        if (d->file && (n > TEXT_SIZE || fwrite(msg->text, 1, n, d->file) != n))
        {
            fprintf(stderr, "Ошибка записи файла\n");
            cancel_download(d);
        }
        break;
    }

    case MSG_FILE_END:
        if (d->file)
        {
            if (fclose(d->file) == 0)
                printf("[FILE] Файл сохранён: %s\n", d->path);

            else
            {
                perror("fclose");
                unlink(d->path);
            }

            d->file = NULL;
        }
        break;
    }
}

//Передача блока файла
static int send_file_block(int fd, FILE **file)
{
    Message msg = { .type = MSG_FILE_DATA };
    size_t n = fread(msg.text, 1, TEXT_SIZE, *file);

    if (ferror(*file)) 
    { 
        perror("fread"); 
        return -1; 
    }

    msg.size = htons((uint16_t)n);

    if (n == 0)
    {
        fclose(*file);
        *file = NULL;
        msg.type = MSG_FILE_END;
    }

    if (send_message(fd, &msg) == -1) return -1;

    if (!*file) printf("[FILE] Файл отправлен\n");

    return 0;
}

//Обработка ввода с клавиатуры текст/файл
static int handle_input(int fd, FILE **upload)
{
    Message msg = { .type = MSG_TEXT };

    if (!fgets(msg.text, sizeof(msg.text), stdin) || !running)
        return 1;

    char *newline = strchr(msg.text, '\n');

    if (newline) *newline = '\0';

    else if (!feof(stdin))
    {
        int ch = getchar();

        if (ch != '\n' && ch != EOF)
        {
            while ((ch = getchar()) != '\n' && ch != EOF);

            fprintf(stderr, "Слишком длинная строка\n");
            return 0;
        }
    }

    if (strcmp(msg.text, "/exit") == 0) return 1;

    if (!msg.text[0]) return 0;

    if (strncmp(msg.text, "/file ", 6) == 0)
    {
        if (*upload)
        {
            fprintf(stderr, "Файл уже отправляется\n");
            return 0;
        }

        const char *path = msg.text + 6;
        const char *filename = strrchr(path, '/');

        filename = filename ? filename + 1 : path;

        if (!*filename) return 0;

        *upload = fopen(path, "rb");

        if (!*upload)
        {
            perror("fopen");
            return 0;
        }

        memmove(msg.text, filename, strlen(filename) + 1);

        msg.type = MSG_FILE_START;
    }

    return send_message(fd, &msg);
}


//Основная функция работы клиента
int main(int argc, char *argv[])
{
    if (argc != 3 || !argv[2][0] || strlen(argv[2]) >= NAME_SIZE)
    {
        fprintf(stderr, "Usage: %s <server_ip> <name>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (setup_signals() == -1)
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    int fd = create_client_socket(argv[1]);

    if (fd == -1)
    {
        perror("connect");
        return EXIT_FAILURE;
    }

    setvbuf(stdin, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);

    Message msg = { .type = MSG_JOIN };

    snprintf(msg.name, sizeof(msg.name), "%s", argv[2]);

    if (send_message(fd, &msg) == -1)
    {
        close(fd);
        return EXIT_FAILURE;
    }

    printf("Подключён как %s. Команды: /file <путь>, /exit\n", argv[2]);

    struct pollfd fds[2] = {
        { .fd = fd, .events = POLLIN },
        { .fd = STDIN_FILENO, .events = POLLIN }
    };

    Message input;
    size_t received = 0;
    FILE *upload = NULL;

    int status = EXIT_SUCCESS;

    while (running)
    {
        fds[0].events = POLLIN | (upload ? POLLOUT : 0); //проверка вводим ли сообщение или отправляем файл и проверяем готовность сокета на запись

        if (poll(fds, 2, 1000) == -1)
        {
            if (errno == EINTR) continue;

            perror("poll");
            status = EXIT_FAILURE;
            break;
        }

        if (!running) break;

        // Получение сообщений
        if (fds[0].revents & POLLIN)
        {
            int result = receive_message(fd, &input, &received);

            if (result == -1) break;
            if (result == 1) process_message(&input);
        }

        // Проверка состояния сокета
        if ((fds[0].revents & (POLLERR | POLLNVAL)) ||
            ((fds[0].revents & POLLHUP) && !(fds[0].revents & POLLIN)))
            break;

        // Проверка ошибок ввода
        if (fds[1].revents & (POLLERR | POLLNVAL))
        {
            status = EXIT_FAILURE;
            break;
        }

        // Чтение данных с клавиатуры
        if (fds[1].revents & (POLLIN | POLLHUP))
        {
            int result = handle_input(fd, &upload);

            if (result == -1)
            {
                status = EXIT_FAILURE;
                break;
            }

            if (result == 1)
            {
                Message leave = { .type = MSG_LEAVE };
                send_message(fd, &leave);
                break;
            }
        }

        // Отправка очередного блока файла
        if (upload && (fds[0].revents & POLLOUT))
        {
            if (send_file_block(fd, &upload) == -1)
            {
                status = EXIT_FAILURE;
                break;
            }
        }
    }

    if (upload) fclose(upload);

    for (int i = 0; i < MAX_CLIENTS; i++)
        cancel_download(&downloads[i]);

    close(fd);
    printf("Отключён\n");
    return status;
}