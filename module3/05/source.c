#include "header.h"
#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SHM_NAME "/task5_memory"
#define SEM_NAME "/task5_semaphore"
#define MEMORY_SIZE 1024
#define MAX_NUMBERS 10

typedef struct {
    size_t next;
    size_t count;
    int numbers[];
} Block;

typedef struct {
    size_t used;
    size_t first;
    size_t last;
    size_t total;
    size_t processed;
    int finished;
    _Alignas(max_align_t) unsigned char data[MEMORY_SIZE];
} SharedMemory;

static int lock_memory(sem_t *sem)
{
    while (sem_wait(sem) == -1)
    {
        if (errno != EINTR)
            return -1;
    }

    return 0;
}

// Размер блока с учетом выравнивания
static size_t block_size(size_t count)
{
    size_t size = sizeof(Block) + count * sizeof(int);
    size_t alignment = _Alignof(Block);

    return (size + alignment - 1) / alignment * alignment;
}

// Получение адреса блока по смещению
static Block *get_block(SharedMemory *memory, size_t offset)
{
    return (Block *)((unsigned char *)memory + offset);
}

// Подключение разделяемой памяти
static SharedMemory *map_memory(int fd)
{
    SharedMemory *memory = mmap(NULL, sizeof(SharedMemory), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

    if (memory == MAP_FAILED)
        perror("mmap");

    close(fd);

    return memory;
}

// Создание нового набора чисел
static int add_block(SharedMemory *memory)
{
    size_t remaining = MEMORY_SIZE - memory->used;
    size_t max_count = MAX_NUMBERS;

    while (max_count > 0 && block_size(max_count) > remaining)
        --max_count;

    if (max_count == 0)
        return 0;

    size_t count = 1 + (size_t)(rand() % (int)max_count);
    size_t offset = offsetof(SharedMemory, data) + memory->used;

    Block *block = get_block(memory, offset);

    block->next = 0;
    block->count = count;

    for (size_t i = 0; i < count; ++i)
    {
        block->numbers[i] = rand() % 201 - 100;
    }

    if (memory->first == 0)
        memory->first = offset;
    else
        get_block(memory, memory->last)->next = offset;

    memory->last = offset;
    memory->used += block_size(count);
    ++memory->total;

    printf("Производитель: набор %zu, элементов %zu.\n", memory->total, count);

    return 1;
}

static void process_block(SharedMemory *memory)
{
    size_t offset = memory->first;
    size_t number = 0;

    while (offset != 0)
    {
        Block *block = get_block(memory, offset);
        ++number;

        if (block->count != 0)
        {
            int minimum = block->numbers[0];
            int maximum = block->numbers[0];

            for (size_t i = 1; i < block->count; ++i)
            {
                if (block->numbers[i] < minimum)
                    minimum = block->numbers[i];

                if (block->numbers[i] > maximum)
                    maximum = block->numbers[i];
            }

            printf("Потребитель %ld: набор %zu, min=%d, max=%d\n",
                   (long)getpid(), number, minimum, maximum);

            block->count = 0;
            ++memory->processed;

            return;
        }

        offset = block->next;
    }
}

int run_producer(void)
{
    int fd = shm_open(SHM_NAME, O_CREAT | O_EXCL | O_RDWR, 0600);

    if (fd == -1)
    {
        perror("shm_open");
        return 1;
    }

    if (ftruncate(fd, sizeof(SharedMemory)) == -1)
    {
        perror("ftruncate");
        close(fd);
        shm_unlink(SHM_NAME);
        return 1;
    }

    SharedMemory *memory = map_memory(fd);

    if (memory == MAP_FAILED)
    {
        shm_unlink(SHM_NAME);
        return 1;
    }

    memset(memory, 0, sizeof(*memory));

    sem_t *sem = sem_open(SEM_NAME, O_CREAT | O_EXCL, 0600, 1);

    if (sem == SEM_FAILED)
    {
        perror("sem_open");
        munmap(memory, sizeof(*memory));
        shm_unlink(SHM_NAME);
        return 1;
    }

    srand((unsigned int)(time(NULL) ^ getpid()));

    printf("Производитель запущен.\n");

    int result = 0;

    for (;;)
    {
        if (lock_memory(sem) == -1)
        {
            perror("sem_wait");
            result = 1;
            break;
        }

        if (!memory->finished && !add_block(memory))
        {
            memory->finished = 1;
            printf("Память заполнена. Создано наборов: %zu.\n", memory->total);
        }

        int done = memory->finished && memory->processed == memory->total;

        if (sem_post(sem) == -1)
        {
            perror("sem_post");
            result = 1;
            break;
        }

        if (done) break;

        sleep(1);
    }

    if (sem_unlink(SEM_NAME) == -1)
    {
        perror("sem_unlink");
        result = 1;
    }

    if (shm_unlink(SHM_NAME) == -1)
    {
        perror("shm_unlink");
        result = 1;
    }

    if (munmap(memory, sizeof(*memory)) == -1)
    {
        perror("munmap");
        result = 1;
    }

    if (sem_close(sem) == -1)
    {
        perror("sem_close");
        result = 1;
    }

    if (result == 0)
        printf("Все наборы обработаны. Ресурсы освобождены.\n");

    return result;
}

int run_consumer(void)
{
    sem_t *sem = sem_open(SEM_NAME, 0);

    if (sem == SEM_FAILED)
    {
        perror("sem_open (сначала запустите производителя)");
        return 1;
    }

    int fd = shm_open(SHM_NAME, O_RDWR, 0);

    if (fd == -1)
    {
        perror("shm_open");
        sem_close(sem);
        return 1;
    }

    SharedMemory *memory = map_memory(fd);

    if (memory == MAP_FAILED)
    {
        sem_close(sem);
        return 1;
    }

    printf("Потребитель %ld запущен.\n", (long)getpid());

    int result = 0;

    for (;;)
    {
        if (lock_memory(sem) == -1)
        {
            perror("sem_wait");
            result = 1;
            break;
        }

        process_block(memory);

        int done = memory->finished && memory->processed == memory->total;

        if (sem_post(sem) == -1)
        {
            perror("sem_post");
            result = 1;
            break;
        }

        if (done) break;

        sleep(1);
    }

    if (munmap(memory, sizeof(*memory)) == -1)
    {
        perror("munmap");
        result = 1;
    }

    if (sem_close(sem) == -1)
    {
        perror("sem_close");
        result = 1;
    }

    return result;
}