/* client.c — talks to the server.
   ./client <host> submit <priority 1-10> <message>   sends a job, then prints every status change
   ./client <host> status <id>                        asks for the current status of a job
   ./client <host> cancel <id>                        cancels a job that is still Queued */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "net.h"

static void usage(const char *prog) {
    printf("usage: %s <host> submit <priority 1-10> <message>\n", prog);
    printf("       %s <host> status <id>\n", prog);
    printf("       %s <host> cancel <id>\n", prog);
    exit(1);
}

int main(int argc, char *argv[]) {
    if (argc < 4) usage(argv[0]);
    const char *cmd = argv[2];
    char line[400];

    if (strcmp(cmd, "submit") == 0 && argc == 5) {
        int priority = atoi(argv[3]);
        if (priority < 1 || priority > 10) {
            printf("priority must be between 1 and 10\n");
            return 1;
        }
        snprintf(line, sizeof line, "submit %d %.199s\n", priority, argv[4]);
    } else if ((strcmp(cmd, "status") == 0 || strcmp(cmd, "cancel") == 0) && argc == 4) {
        snprintf(line, sizeof line, "%s %d\n", cmd, atoi(argv[3]));
    } else {
        usage(argv[0]);
    }

    int c = client_connect(argv[1], 5001);      /* dial the number */
    write(c, line, strlen(line));               /* one line = one request */

    char reply[100];
    while (read_line(c, reply, sizeof reply) > 0) {
        printf("client: %s\n", reply);
        /* status and cancel get one answer; submit keeps listening until the end */
        if (strcmp(cmd, "submit") != 0 ||
            strcmp(reply, "Done") == 0 ||
            strcmp(reply, "Cancelled") == 0 ||
            strncmp(reply, "error", 5) == 0)
            break;
    }

    close(c);                                   /* hang up */
    return 0;
}
