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

    char acc[1024];
    acc[0] = '\0';
    size_t acc_len = 0;
    char buf[256];
    int done = 0;

    while (!done) {
        ssize_t n = read(c, buf, sizeof(buf) - 1);
        if (n <= 0) break;
        buf[n] = '\0';

        if (acc_len + (size_t)n >= sizeof(acc)) {
            acc_len = 0;
            acc[0] = '\0';
        }
        memcpy(acc + acc_len, buf, (size_t)n + 1);
        acc_len += (size_t)n;

        char *nl;
        while ((nl = strchr(acc, '\n')) != NULL) {
            *nl = '\0';
            if (strncmp(acc, "out ", 4) == 0)
                printf("%s\n", acc + 4);           /* output of the command */
            else
                printf("client: %s\n", acc);

            int should_stop =
                (strcmp(cmd, "submit") != 0) ||
                (strcmp(acc, "Done") == 0) ||
                (strcmp(acc, "Cancelled") == 0) ||
                (strncmp(acc, "error", 5) == 0);

            size_t rem_len = strlen(nl + 1);
            memmove(acc, nl + 1, rem_len + 1);
            acc_len = rem_len;

            if (should_stop) {
                done = 1;
                break;
            }
        }
    }

    close(c);                                   /* hang up */
    return 0;
}
