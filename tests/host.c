#include "server.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static volatile sig_atomic_t done;
static void quit(int sig) { (void)sig; done = 1; }
static void saved(const char *name) { (void)name; }

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3) return 2;
    signal(SIGINT, quit);
    signal(SIGTERM, quit);
    unsigned short port = argc == 3 ? (unsigned short)atoi(argv[2]) : 0;
    Drop *drop = drop_start("127.0.0.1", port, argv[1]);
    if (!drop) return 1;
    DropState state = drop_state(drop, NULL);
    printf("http://%s/#%s\n", state.host, state.pin);
    fflush(stdout);
    while (!done && (state = drop_state(drop, saved)).status == DROP_RUNNING) usleep(50000);
    drop_stop(drop, saved);
    return done || state.status == DROP_IDLE_TIMEOUT ? 0 : 1;
}
