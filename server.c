//
// Created by bekzod on 08/12/26.
//
/* server.c — takes jobs from clients and hands the most urgent one to a free worker.
   Usage: ./server <port>. One process; select() watches everybody, so nobody blocks anybody.
   Priority 10 = most urgent, 1 = least. Same priority: first come, first served. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/select.h>
#include "net.h"

#define MAX_JOBS 1000

enum { QUEUED, PROCESSING, DONE, CANCELLED };
static const char *state_name[] = { "Queued", "Processing", "Done", "Cancelled" };

struct job {
    int  prio;          /* 1..10 */
    int  state;
    int  client;        /* fd of the client that submitted it, -1 if gone */
    char msg[200];
};
static struct job jobs[MAX_JOBS + 1];   /* job id = index, starting at 1 */
static int njobs = 0;

enum { NONE, CLIENT, WORKER };
static int kind[FD_SETSIZE];            /* what each descriptor is */
static int running[FD_SETSIZE];         /* worker fd -> id of the job it runs, 0 = idle */

static void write_all(int fd, const char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, buf + off, len - off);
        if (n <= 0) break;
        off += (size_t)n;
    }
}

static void write_int(int fd, int val) {
    char digits[32];
    int i = 0;
    if (val == 0) {
        write_all(fd, "0", 1);
        return;
    }
    if (val < 0) {
        write_all(fd, "-", 1);
        val = -val;
    }
    while (val > 0 && i < (int)sizeof(digits)) {
        digits[i++] = (char)('0' + (val % 10));
        val /= 10;
    }
    while (i > 0) {
        i--;
        write_all(fd, &digits[i], 1);
    }
}

/* tell the submitting client the new state of its job */
static void notify(int id) {
    struct job *j = &jobs[id];
    if (j->client == -1) return;
    write_all(j->client, state_name[j->state], strlen(state_name[j->state]));
    write_all(j->client, "\n", 1);
    if (j->state == DONE || j->state == CANCELLED) j->client = -1;
}

/* give the most urgent queued job to every idle worker */
static void dispatch(void) {
    for (int w = 0; w < FD_SETSIZE; w++) {
        if (kind[w] != WORKER || running[w] != 0) continue;

        int best = 0;
        for (int id = 1; id <= njobs; id++)
            if (jobs[id].state == QUEUED && (best == 0 || jobs[id].prio > jobs[best].prio))
                best = id;
        if (best == 0) return;                      /* nothing waiting */

        running[w] = best;
        jobs[best].state = PROCESSING;

        write_all(w, "job ", 4);
        write_int(w, best);
        write_all(w, " ", 1);
        write_all(w, jobs[best].msg, strlen(jobs[best].msg));
        write_all(w, "\n", 1);

        printf("server: job %d (prio %d) -> worker %d\n", best, jobs[best].prio, w);
        notify(best);
    }
}

/* a connection closed */
static void drop(int fd) {
    if (kind[fd] == WORKER && running[fd]) {        /* worker died: put its job back */
        int id = running[fd];
        jobs[id].state = QUEUED;
        notify(id);
    }
    for (int id = 1; id <= njobs; id++)
        if (jobs[id].client == fd) jobs[id].client = -1;
    kind[fd] = NONE;
    running[fd] = 0;
    close(fd);
}

/* one line arrived from fd */
static void handle(int fd) {
    char line[400], cmd[20] = "";
    if (read_line(fd, line, sizeof line) == 0) { drop(fd); return; }
    sscanf(line, "%19s", cmd);

    if (strcmp(cmd, "worker") == 0) {
        kind[fd] = WORKER;
        running[fd] = 0;
        printf("server: worker %d ready\n", fd);

    } else if (strcmp(cmd, "submit") == 0) {
        int prio;
        char msg[200];
        if (sscanf(line, "submit %d %199[^\n]", &prio, msg) != 2 ||
            prio < 1 || prio > 10 || njobs == MAX_JOBS) {
            write_all(fd, "error bad submit\n", 17);
            return;
        }
        int id = ++njobs;
        jobs[id].prio = prio;
        jobs[id].state = QUEUED;
        jobs[id].client = fd;
        strncpy(jobs[id].msg, msg, sizeof(jobs[id].msg) - 1);
        jobs[id].msg[sizeof(jobs[id].msg) - 1] = '\0';

        printf("server: job %d queued (prio %d): %s\n", id, prio, msg);

        write_all(fd, "id", 2);
        write_int(fd, id);
        write_all(fd, "\n", 1);

        notify(id);

    } else if (strcmp(cmd, "status") == 0 || strcmp(cmd, "cancel") == 0) {
        int id;
        if (sscanf(line, "%*s %d", &id) != 1 || id < 1 || id > njobs) {
            write_all(fd, "error no such job\n", 18);
        } else if (cmd[0] == 's') {                 /* status */
            write_all(fd, state_name[jobs[id].state], strlen(state_name[jobs[id].state]));
            write_all(fd, "\n", 1);
        } else if (jobs[id].state == QUEUED) {      /* cancel */
            jobs[id].state = CANCELLED;
            notify(id);
            write_all(fd, "Cancelled\n", 10);
            printf("server: job %d cancelled\n", id);
        } else {
            write_all(fd, "error job is ", 13);
            write_all(fd, state_name[jobs[id].state], strlen(state_name[jobs[id].state]));
            write_all(fd, ", cannot cancel\n", 16);
        }

    } else if (strcmp(cmd, "out") == 0) {           /* one line of command output */
        int id = running[fd];
        if (kind[fd] == WORKER && id != 0 && jobs[id].client != -1) {
            write_all(jobs[id].client, line, strlen(line));     /* pass it to the client */
            write_all(jobs[id].client, "\n", 1);
        }

    } else if (strcmp(cmd, "done") == 0) {          /* worker finished its job */
        int id;
        if (kind[fd] == WORKER && sscanf(line, "done %d", &id) == 1 && id == running[fd]) {
            jobs[id].state = DONE;
            running[fd] = 0;
            printf("server: job %d done\n", id);
            notify(id);
        }

    } else {
        write_all(fd, "error unknown command\n", 22);
    }
}

int main(int argc, char *argv[]) {
    int port = argc == 2 ? atoi(argv[1]) : 0;
    if (port < 1 || port > 65535) { printf("usage: %s <port>\n", argv[0]); return 1; }

    signal(SIGPIPE, SIG_IGN);                       /* a vanished client must not kill us */
    setvbuf(stdout, NULL, _IOLBF, 0);               /* flush every line, so logs are live */
    int L = server_listen(port);
    int maxfd = L;
    printf("server: waiting on port %d\n", port);

    while (1) {
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(L, &rd);
        for (int fd = 0; fd <= maxfd; fd++)
            if (kind[fd]) FD_SET(fd, &rd);

        select(maxfd + 1, &rd, NULL, NULL, NULL);   /* sleep until something happens */

        if (FD_ISSET(L, &rd)) {                     /* new connection */
            int c = server_accept(L);
            kind[c] = CLIENT;
            if (c > maxfd) maxfd = c;
        }
        for (int fd = 0; fd <= maxfd; fd++)
            if (kind[fd] && FD_ISSET(fd, &rd)) handle(fd);

        dispatch();
    }
}
