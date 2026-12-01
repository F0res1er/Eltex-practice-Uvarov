#include "header.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char *argv[])
{
    if (argc != 2) 
    {
        fprintf(stderr, "Использование: %s producer | consumer\n", argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "producer") == 0) 
    {
        return run_producer();
    }

    if (strcmp(argv[1], "consumer") == 0) 
    {
        return run_consumer();
    }

    fprintf(stderr, "Неизвестный режим: %s\n", argv[1]);
    return 1;
}
