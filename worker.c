/* worker.c — receives a command from the server, runs it, sends the output back.
   Usage: ./worker <host>        e.g.  ./worker localhost */
#include <stdio.h>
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

int main(int argc, char *argv[]) {
    if (argc != 2) { printf("usage: %s <host>\n", argv[0]); return 1; }

    setvbuf(stdout, NULL, _IOLBF, 0);
    int c = client_connect(argv[1], 5001);
    send_str(c, "worker\n");                    /* introduce myself */
    printf("worker: waiting for jobs\n");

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
    return 0;
}
