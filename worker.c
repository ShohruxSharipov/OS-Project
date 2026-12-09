/* worker.c — receives jobs from the server, prints them, reports back.
   Usage: ./worker <host>        e.g.  ./worker localhost */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "net.h"

int main(int argc, char *argv[]) {
    if (argc != 2) { printf("usage: %s <host>\n", argv[0]); return 1; }

    setvbuf(stdout, NULL, _IOLBF, 0);               /* flush every line, so logs are live */
    int c = client_connect(argv[1], 5001);
    write(c, "worker\n", 7);                        /* introduce myself */
    printf("worker: waiting for jobs\n");

    char line[400];
    while (read_line(c, line, sizeof line) > 0) {   /* 0 = server closed */
        int id;
        char msg[200];
        if (sscanf(line, "job %d %199[^\n]", &id, msg) != 2) continue;

        printf("worker: job %d: %s\n", id, msg);    /* the "work" */
        const char *s = getenv("WORK_SECONDS");      /* default 5, tests set it lower */
        sleep(s ? atoi(s) : 5);                     /* pretend it takes time, so Processing is visible */

        dprintf(c, "done %d\n", id);                /* report back */
    }

    printf("worker: server closed the connection\n");
    close(c);
    return 0;
}
