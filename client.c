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

static void write_all(int fd, const char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, buf + off, len - off);
        if (n <= 0) break;
        off += (size_t)n;
    }
}

int main(int argc, char *argv[]) {
    if (argc < 4) usage(argv[0]);
    const char *cmd = argv[2];

    if (strcmp(cmd, "submit") == 0 && argc == 5) {
        int priority = atoi(argv[3]);
        if (priority < 1 || priority > 10) {
            printf("priority must be between 1 and 10\n");
            return 1;
        }
    } else if (!((strcmp(cmd, "status") == 0 || strcmp(cmd, "cancel") == 0) && argc == 4)) {
        usage(argv[0]);
    }

    int c = client_connect(argv[1], 5001);

    if (strcmp(cmd, "submit") == 0) {
        size_t mlen = strlen(argv[4]);
        if (mlen > 199) mlen = 199;
        write_all(c, "submit ", 7);
        write_all(c, argv[3], strlen(argv[3]));
        write_all(c, " ", 1);
        write_all(c, argv[4], mlen);
        write_all(c, "\n", 1);
    } else {
        int id = atoi(argv[3]);
        char digits[32];
        int i = 0;
        write_all(c, cmd, strlen(cmd));
        write_all(c, " ", 1);
        if (id == 0) {
            write_all(c, "0", 1);
        } else {
            int tmp = id < 0 ? -id : id;
            if (id < 0) write_all(c, "-", 1);
            while (tmp > 0 && i < (int)sizeof(digits)) {
                digits[i++] = (char)('0' + (tmp % 10));
                tmp /= 10;
            }
            while (i > 0) {
                i--;
                write_all(c, &digits[i], 1);
            }
        }
        write_all(c, "\n", 1);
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

    close(c);
    return 0;
}
