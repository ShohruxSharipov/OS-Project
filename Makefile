CC = gcc
CFLAGS = -Wall -Wextra -std=gnu11

# net.c bo'lsa, u ham qo'shib kompilyatsiya qilinadi
NET = $(wildcard net.c)
HDR = $(wildcard net.h)

all: server worker client

server: server.c $(NET) $(HDR)
	$(CC) $(CFLAGS) -o $@ $< $(NET)

worker: worker.c $(NET) $(HDR)
	$(CC) $(CFLAGS) -o $@ $< $(NET)

client: client.c $(NET) $(HDR)
	$(CC) $(CFLAGS) -o $@ $< $(NET)

clean:
	rm -f server worker client

.PHONY: all clean
