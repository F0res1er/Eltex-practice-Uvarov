#include "header.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char *argv[])
{
    if (install_signal_handler() == -1) return 1;

    if (argc == 2 && strcmp(argv[1], "-b") == 0) 
    {
        return run_broker();
    }

    if (argc == 3 && strcmp(argv[1], "-p") == 0) 
    {
        return run_publisher(argv[2]);
    }

    if (argc >= 3 && strcmp(argv[1], "-s") == 0) 
    {
        return run_subscriber(argc - 2, argv + 2);
    }

    fprintf(stderr, "  %s -b\n", argv[0]);
    fprintf(stderr, "  %s -p <тема>\n", argv[0]);
    fprintf(stderr, "  %s -s <тема1> [тема2 ...]\n", argv[0]);

    return 1;
}