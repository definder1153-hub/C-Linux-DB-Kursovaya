CC = gcc
CFLAGS = -Wall -Wextra -pthread
TARGETS = server client

all: $(TARGETS)

server: server.c db.c
	$(CC) $(CFLAGS) -o server server.c db.c

client: client.c
	$(CC) $(CFLAGS) -o client client.c

clean:
	rm -f server client database.dat /tmp/db_socket

run-server: server
	./server

run-client: client
	./client