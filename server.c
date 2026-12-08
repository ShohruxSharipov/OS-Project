//
// Created by bekzod on 08/12/26.
//
/* server.c — takes jobs from clients and hands the most urgent one to a free worker.
   Port 5001. One process; select() watches everybody, so nobody blocks anybody.
   Priority 10 = most urgent, 1 = least. Same priority: first come, first served. */
#include <stdio.h>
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

/* tell the submitting client the new state of its job */
static void notify(int id) {
    struct job *j = &jobs[id];
    if (j->client == -1) return;
    dprintf(j->client, "%s\n", state_name[j->state]);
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
        dprintf(w, "job %d %s\n", best, jobs[best].msg);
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
            dprintf(fd, "error bad submit\n");
            return;
        }
        int id = ++njobs;
        jobs[id].prio = prio;
        jobs[id].state = QUEUED;
        jobs[id].client = fd;
        snprintf(jobs[id].msg, sizeof jobs[id].msg, "%s", msg);
        printf("server: job %d queued (prio %d): %s\n", id, prio, msg);
        dprintf(fd, "id %d\n", id);
        notify(id);                                 /* -> Queued */

    } else if (strcmp(cmd, "status") == 0 || strcmp(cmd, "cancel") == 0) {
        int id;
        if (sscanf(line, "%*s %d", &id) != 1 || id < 1 || id > njobs) {
            dprintf(fd, "error no such job\n");
        } else if (cmd[0] == 's') {                 /* status */
            dprintf(fd, "%s\n", state_name[jobs[id].state]);
        } else if (jobs[id].state == QUEUED) {      /* cancel */
            jobs[id].state = CANCELLED;
            notify(id);                             /* tell the submitter too */
            dprintf(fd, "Cancelled\n");
            printf("server: job %d cancelled\n", id);
        } else {
            dprintf(fd, "error job is %s, cannot cancel\n", state_name[jobs[id].state]);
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
        dprintf(fd, "error unknown command\n");
    }
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);                       /* a vanished client must not kill us */
    setvbuf(stdout, NULL, _IOLBF, 0);               /* flush every line, so logs are live */
    int L = server_listen(5001);
    int maxfd = L;
    printf("server: waiting on port 5001\n");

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