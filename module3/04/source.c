#include "header.h"
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>

#define MEMORY_SIZE 1024
#define MAX_NUMBERS 10
#define SHM_ID 'M'
#define SEM_ID 'S'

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

union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

static int get_keys(key_t *shm_key, key_t *sem_key)
{
    *shm_key = ftok(".", SHM_ID);
    *sem_key = ftok(".", SEM_ID);

    if (*shm_key == -1 || *sem_key == -1)
    {
        perror("ftok");
        return -1;
    }

    return 0;
}

// Операция над семафором
static int semaphore_op(int semid, short operation)
{
    struct sembuf op = {0, operation, SEM_UNDO};

    while (semop(semid, &op, 1) == -1)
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

    printf("Производитель: набор %zu, элементов %zu.\n",
           memory->total, count);

    return 1;
}

//Обработка блока потребителем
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

static int wait_consumers(int shmid)
{
    struct shmid_ds info;

    for (;;)
    {
        if (shmctl(shmid, IPC_STAT, &info) == -1)
        {
            perror("shmctl");
            return -1;
        }

        if (info.shm_nattch <= 1)
            return 0;

        sleep(1);
    }
}

int run_producer(void)
{
    key_t shm_key, sem_key;

    if (get_keys(&shm_key, &sem_key) == -1)
        return 1;

    int shmid = shmget(shm_key, sizeof(SharedMemory), IPC_CREAT | IPC_EXCL | 0600);

    if (shmid == -1)
    {
        perror("shmget");
        return 1;
    }

    SharedMemory *memory = shmat(shmid, NULL, 0);

    if (memory == (void *)-1)
    {
        perror("shmat");
        shmctl(shmid, IPC_RMID, NULL);
        return 1;
    }

    memset(memory, 0, sizeof(*memory));

    int semid = semget(sem_key, 1, IPC_CREAT | IPC_EXCL | 0600);

    if (semid == -1)
    {
        perror("semget");
        shmdt(memory);
        shmctl(shmid, IPC_RMID, NULL);
        return 1;
    }

    union semun arg;
    arg.val = 1;

    if (semctl(semid, 0, SETVAL, arg) == -1)
    {
        perror("semctl");
        shmdt(memory);
        shmctl(shmid, IPC_RMID, NULL);
        semctl(semid, 0, IPC_RMID);
        return 1;
    }

    srand((unsigned int)(time(NULL) ^ getpid()));

    printf("Производитель запущен.\n");

    int result = 0;

    for (;;)
    {
        if (semaphore_op(semid, -1) == -1)
        {
            perror("semop");
            result = 1;
            break;
        }

        if (!memory->finished && !add_block(memory))
        {
            memory->finished = 1;
            printf("Память заполнена. Создано наборов: %zu.\n", memory->total);
        }

        int done = memory->finished && memory->processed == memory->total;

        if (semaphore_op(semid, 1) == -1)
        {
            perror("semop");
            result = 1;
            break;
        }

        if (done)
            break;

        sleep(1);
    }

    if (result == 0 && wait_consumers(shmid) == -1)
        result = 1;

    if (shmdt(memory) == -1)
    {
        perror("shmdt");
        result = 1;
    }

    if (shmctl(shmid, IPC_RMID, NULL) == -1)
    {
        perror("shmctl");
        result = 1;
    }

    if (semctl(semid, 0, IPC_RMID) == -1)
    {
        perror("semctl");
        result = 1;
    }

    if (result == 0)
        printf("Все наборы обработаны. Ресурсы освобождены.\n");

    return result;
}

int run_consumer(void)
{
    key_t shm_key, sem_key;

    if (get_keys(&shm_key, &sem_key) == -1)
        return 1;

    int semid = semget(sem_key, 1, 0600);
    int shmid = shmget(shm_key, sizeof(SharedMemory), 0600);

    if (semid == -1 || shmid == -1)
    {
        fprintf(stderr, "Не удалось подключиться. Сначала запустите производителя.\n");
        return 1;
    }

    SharedMemory *memory = shmat(shmid, NULL, 0);

    if (memory == (void *)-1)
    {
        perror("shmat");
        return 1;
    }

    printf("Потребитель %ld запущен.\n", (long)getpid());
    int result = 0;
    for (;;)
    {
        if (semaphore_op(semid, -1) == -1)
        {
            perror("semop");
            result = 1;
            break;
        }

        process_block(memory);
        int done = memory->finished && memory->processed == memory->total;

        if (semaphore_op(semid, 1) == -1)
        {
            perror("semop");
            result = 1;
            break;
        }

        if (done) break;

        sleep(1);
    }

    if (shmdt(memory) == -1)
    {
        perror("shmdt");
        result = 1;
    }

    return result;
}