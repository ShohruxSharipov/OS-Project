/* worker.c — receives a command from the server, runs it, sends the output back.
   Usage: ./worker <host> <port> <K>   e.g.  ./worker 127.0.0.1 5000 1
   K processes are started, so up to K jobs run at the same time. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "net.h"

static void send_str(int fd, const char *s) {
    write(fd, s, strlen(s));
}

/* run cmd in a child process and send every output line to the server */
static void run_command(int server, const char *cmd) {
    int p[2];                                   /* p[0] = read end, p[1] = write end */
    if (pipe(p) == -1) { perror("pipe"); return; }

    pid_t pid = fork();
    if (pid == -1) { perror("fork"); close(p[0]); close(p[1]); return; }

    if (pid == 0) {                             /* child: becomes the command */
        close(server);
        close(p[0]);
        close(0);                               /* the command gets no keyboard input */
        dup2(p[1], 1);                          /* stdout -> pipe */
        dup2(p[1], 2);                          /* stderr -> pipe */
        close(p[1]);
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        perror("execl");                        /* reached only if exec failed */
        _exit(127);
    }

    close(p[1]);                                /* parent only reads */
    char line[300];
    while (read_line(p[0], line, sizeof line) > 0) {
        send_str(server, "out ");
        send_str(server, line);
        send_str(server, "\n");
    }
    close(p[0]);
    waitpid(pid, NULL, 0);
}

/* one worker: its own connection to the server, one job at a time */
static void work(const char *host, int port) {
    int c = client_connect(host, port);
    send_str(c, "worker\n");                    /* introduce myself */

    char line[400];
    while (read_line(c, line, sizeof line) > 0) {   /* 0 = server closed */
        char id[16];
        char cmd[200];
        if (sscanf(line, "job %15s %199[^\n]", id, cmd) != 2) continue;

        run_command(c, cmd);

        send_str(c, "done ");                   /* report back, after all output */
        send_str(c, id);
        send_str(c, "\n");
    }

    printf("worker: server closed the connection\n");
    close(c);
}

int main(int argc, char *argv[]) {
    int port = argc == 4 ? atoi(argv[2]) : 0;
    int k = argc == 4 ? atoi(argv[3]) : 0;
    if (port < 1 || port > 65535 || k < 1) {
        printf("usage: %s <host> <port> <K>\n", argv[0]);
        return 1;
    }

    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("worker: waiting for jobs\n");

    for (int i = 0; i < k; i++) {
        if (fork() == 0) {                      /* child: one of the K workers */
            work(argv[1], port);
            return 0;
        }
    }

    for (int i = 0; i < k; i++)                 /* parent: wait for all K */
        wait(NULL);
    return 0;
}
