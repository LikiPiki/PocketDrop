#pragma once

#include <stdbool.h>

#define DROP_HTTP_PORT 80

typedef struct Drop Drop;
typedef void (*SavedBook)(const char *name);

typedef enum { DROP_RUNNING, DROP_STOPPED, DROP_IDLE_TIMEOUT } DropStatus;

typedef struct {
    char host[24];
    char pin[7];
    unsigned saved;
    unsigned recovered;
    bool receiving;
    DropStatus status;
} DropState;

/* Use one UI thread for these calls. A non-NULL callback consumes the
   pending book notifications on that thread; NULL only reads status. */
Drop *drop_start(const char *ip, unsigned short port, const char *root);
DropState drop_state(Drop *drop, SavedBook notify);
unsigned drop_stop(Drop *drop, SavedBook notify);
