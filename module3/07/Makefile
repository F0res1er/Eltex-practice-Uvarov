CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -Wpedantic -D_POSIX_C_SOURCE=200809L

.PHONY: all clean

all: client server

client: client.o source.o
	$(CC) $^ -o $@

server: server.o source.o
	$(CC) $^ -o $@

%.o: %.c header.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.o client server