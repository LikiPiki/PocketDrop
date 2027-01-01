#include "server.h"
#include "books.h"
#include "page.h"
#include "picohttpparser.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define CLIENTS 6
#define SAVED_QUEUE 64
#ifndef IDLE_SECONDS
#define IDLE_SECONDS 180
#endif

typedef struct {
    int fd;
    enum { HEADERS, UPLOAD, REPLY, DRAIN } phase;
    time_t deadline;
    size_t used, remaining;
    char buffer[8192];
    const char *body;
    Book book;
} Client;

struct Drop {
    pthread_t thread;
    atomic_bool stop;
    pthread_mutex_t lock; /* Protects the state snapshot and its notification queue. */
    DropState state;
    char pending[SAVED_QUEUE][NAME_LIMIT + 1];
    size_t count;

    int dir, listener;
    Client clients[CLIENTS];
    char origin[40], auth[40];
    bool default_port;
    unsigned failures;
    time_t blocked_until, last_use;
};

static time_t now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec;
}

static void set_receiving(Drop *s, bool active) {
    pthread_mutex_lock(&s->lock);
    s->state.receiving = active;
    pthread_mutex_unlock(&s->lock);
}

static void discard(Drop *s, Client *c) {
    if (c->phase == UPLOAD) {
        book_cancel(&c->book, s->dir);
        set_receiving(s, false);
    }
    close(c->fd);
    c->fd = -1;
}

static void reply(Client *c, int status, const char *text) {
    const char *reason = "Bad Request";
    switch (status) {
    case 200: reason = "OK"; break;
    case 201: reason = "Created"; break;
    case 401: reason = "Unauthorized"; break;
    case 403: reason = "Forbidden"; break;
    case 404: reason = "Not Found"; break;
    case 409: reason = "Conflict"; break;
    case 411: reason = "Length Required"; break;
    case 413: reason = "Content Too Large"; break;
    case 422: reason = "Unprocessable Content"; break;
    case 429: reason = "Too Many Requests"; break;
    case 500: reason = "Internal Server Error"; break;
    case 503: reason = "Service Unavailable"; break;
    case 507: reason = "Insufficient Storage"; break;
    }
    c->body = text ? text : reason;
    c->remaining = strlen(c->body);
    c->used = (size_t)snprintf(c->buffer, sizeof c->buffer,
        "HTTP/1.1 %d %s\r\nConnection: close\r\nContent-Type: %s; charset=utf-8\r\n"
        "Content-Length: %zu\r\nCache-Control: no-store\r\nReferrer-Policy: same-origin\r\n"
        "X-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'none'; "
        "style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; "
        "form-action 'none'; frame-ancestors 'none'; base-uri 'none'\r\n\r\n",
        status, reason, text == page ? "text/html" : "text/plain", c->remaining);
    c->phase = REPLY;
    c->deadline = now() + 8;
}

/* Each connection serves just one request. Half-close after a response so
   an early rejection (e.g. duplicate book) can reach a still-sending client. */
static void send_reply(Drop *s, Client *c) {
    const char *data = c->used ? c->buffer : c->body;
    size_t size = c->used ? c->used : c->remaining;
    ssize_t n = send(c->fd, data, size, MSG_NOSIGNAL);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (n <= 0) { discard(s, c); return; }
    if (c->used) {
        c->used -= (size_t)n;
        if (c->used) memmove(c->buffer, c->buffer + n, c->used);
    } else {
        c->body += n;
        c->remaining -= (size_t)n;
    }
    if (!c->used && !c->remaining) {
        shutdown(c->fd, SHUT_WR);
        c->phase = DRAIN;
        c->deadline = now() + 2;
    }
}

static bool equal(const char *p, size_t len, const char *str) {
    return p && len == strlen(str) && !memcmp(p, str, len);
}

typedef struct phr_header Header;

static bool is_header(const Header *h, const char *key) {
    return h->name_len == strlen(key) && !strncasecmp(h->name, key, h->name_len);
}

static bool value_is(const Header *h, const char *value) {
    return h && equal(h->value, h->value_len, value);
}

/* Browsers omit :80. An explicit :80 is equivalent only on that listener. */
static bool address_is(const Header *h, const char *address, bool default_port) {
    if (!h) return false;
    size_t n = h->value_len;
    if (default_port && n >= 3 && !memcmp(h->value + n - 3, ":80", 3)) n -= 3;
    return equal(h->value, n, address);
}

static int parse_length(const Header *length, size_t *out) {
    if (!length || !length->value_len) return 411;
    size_t n = 0;
    for (size_t i = 0; i < length->value_len; ++i) {
        unsigned digit = (unsigned)(length->value[i] - '0');
        if (digit > 9) return 400;
        if (n > (BOOK_LIMIT - digit) / 10) return 413;
        n = n * 10 + digit;
    }
    *out = n;
    return 0;
}

static void receive_book(Drop *s, Client *c, const char *data, size_t n) {
    int error = n > c->remaining ? 400 : book_write(&c->book, data, n);
    if (!error) {
        c->remaining -= n;
        s->last_use = now();
        c->deadline = s->last_use + 30;
        if (c->remaining || atomic_load(&s->stop)) return;
        error = book_commit(&c->book, s->dir);
        s->last_use = now(); /* Slow storage can spend time flushing a large book. */
    }
    if (error) book_cancel(&c->book, s->dir);
    pthread_mutex_lock(&s->lock);
    s->state.receiving = false;
    if (!error) {
        ++s->state.saved;
        strcpy(s->pending[s->count++], c->book.name);
    }
    pthread_mutex_unlock(&s->lock);
    reply(c, error ? error : 201, NULL);
}

/* Returns 0 once a request is handled; otherwise returns the HTTP error. */
static int request(Drop *s, Client *c, size_t previous) {
    Header headers[48];
    size_t count = sizeof headers / sizeof *headers;
    const char *method, *path;
    size_t method_len, path_len;
    int version;
    int end = phr_parse_request(c->buffer, c->used, &method, &method_len,
                                &path, &path_len, &version, headers, &count, previous);
    if (end == -2 && c->used < sizeof c->buffer) return 0;
    if (end < 0 || version != 1) return 400;
    const Header *host = NULL, *origin = NULL, *pin = NULL, *auth = NULL;
    const Header *length = NULL, *name = NULL;
    for (size_t i = 0; i < count; ++i) {
        Header *h = &headers[i];
        const Header **field;
        if (!h->name || is_header(h, "Transfer-Encoding")) return 400;
        if (is_header(h, "Host")) field = &host;
        else if (is_header(h, "Origin")) field = &origin;
        else if (is_header(h, "Content-Length")) field = &length;
        else if (is_header(h, "X-PIN")) field = &pin;
        else if (is_header(h, "Authorization")) field = &auth;
        else if (is_header(h, "X-Book-Name")) field = &name;
        else continue;
        if (*field) return 400;
        *field = h;
    }
    if (!address_is(host, s->state.host, s->default_port) ||
        (origin && !address_is(origin, s->origin, s->default_port))) return 403;
    size_t extra = c->used - (size_t)end;
    if (equal(method, method_len, "GET") && equal(path, path_len, "/")) {
        if (extra || (length && !value_is(length, "0"))) return 400;
        reply(c, 200, page);
        return 0;
    }
    if (!equal(method, method_len, "POST")) return 404;
    if (equal(path, path_len, "/pair")) {
        if (extra || (length && !value_is(length, "0"))) return 400;
        if (now() < s->blocked_until) return 429;
        if (!value_is(pin, s->state.pin)) {
            if (++s->failures < 5) return 401;
            s->blocked_until = now() + 30;
            s->failures = 0;
            return 429;
        }
        s->failures = 0;
        s->last_use = now();
        reply(c, 200, s->auth + 7);
        return 0;
    }
    if (!equal(path, path_len, "/upload")) return 404;
    if (!value_is(auth, s->auth)) return 401;
    int error = parse_length(length, &c->remaining);
    if (error) return error;
    if (!c->remaining || !name || !book_name(c->book.name, name->value, name->value_len)) return 422;
    if (extra > c->remaining) return 400;
    pthread_mutex_lock(&s->lock);
    bool busy = s->state.receiving || s->count == SAVED_QUEUE;
    pthread_mutex_unlock(&s->lock);
    if (busy) return 503;
    error = book_begin(&c->book, s->dir, c->remaining);
    if (error) return error;
    c->phase = UPLOAD;
    set_receiving(s, true);
    receive_book(s, c, c->buffer + end, extra);
    return 0;
}

static void read_client(Drop *s, Client *c) {
    char chunk[32 * 1024];
    bool headers = c->phase == HEADERS;
    ssize_t n = recv(c->fd, headers ? c->buffer + c->used : chunk,
                     headers ? sizeof c->buffer - c->used : sizeof chunk, 0);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (n <= 0) { discard(s, c); return; }
    if (headers) {
        size_t previous = c->used;
        c->used += (size_t)n;
        int error = request(s, c, previous);
        if (error) reply(c, error, NULL);
    } else if (c->phase == UPLOAD) {
        receive_book(s, c, chunk, (size_t)n);
    }
}

static bool nonblocking(int fd) {
    return !fcntl(fd, F_SETFL, O_NONBLOCK) && !fcntl(fd, F_SETFD, FD_CLOEXEC);
}

static void accept_client(Drop *s) {
    int fd = accept(s->listener, NULL, NULL);
    if (fd < 0) return;
    if (nonblocking(fd)) {
        for (size_t i = 0; i < CLIENTS; ++i) {
            Client *c = &s->clients[i];
            if (c->fd >= 0) continue;
            c->fd = fd;
            c->phase = HEADERS;
            c->used = 0;
            c->deadline = now() + 8;
            return;
        }
    }
    close(fd);
}

static void *serve(void *arg) {
    Drop *s = arg;
    struct pollfd fds[CLIENTS + 1];
    DropStatus status = DROP_STOPPED;
    s->last_use = now();
    while (!atomic_load(&s->stop)) {
        if (now() - s->last_use >= IDLE_SECONDS) {
            status = DROP_IDLE_TIMEOUT;
            break;
        }
        fds[0] = (struct pollfd){s->listener, POLLIN, 0};
        for (size_t i = 0; i < CLIENTS; ++i) {
            Client *c = &s->clients[i];
            fds[i + 1] = (struct pollfd){c->fd, c->phase == REPLY ? POLLOUT : POLLIN, 0};
        }
        int ready = poll(fds, CLIENTS + 1, 200);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0 || (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))) break;
        for (size_t i = 0; i < CLIENTS && !atomic_load(&s->stop); ++i) {
            Client *c = &s->clients[i];
            if (c->fd < 0) continue;
            int events = fds[i + 1].revents;
            if (now() >= c->deadline || (events & (POLLERR | POLLNVAL))) discard(s, c);
            else if (events & POLLOUT) send_reply(s, c);
            else if (events & POLLIN) read_client(s, c);
            else if (events & POLLHUP) discard(s, c);
        }
        if (fds[0].revents & POLLIN) accept_client(s);
    }
    close(s->listener);
    for (size_t i = 0; i < CLIENTS; ++i)
        if (s->clients[i].fd >= 0) discard(s, &s->clients[i]);
    pthread_mutex_lock(&s->lock);
    s->state.status = status;
    pthread_mutex_unlock(&s->lock);
    return NULL;
}

static bool credentials(Drop *s) {
    uint32_t pin;
    unsigned char token[16];
    do {
        if (!random_bytes(&pin, sizeof pin)) return false;
    } while (pin >= 4294000000U);
    snprintf(s->state.pin, sizeof s->state.pin, "%06u", (unsigned)(pin % 1000000));
    if (!random_bytes(token, sizeof token)) return false;
    strcpy(s->auth, "Bearer ");
    for (size_t i = 0; i < sizeof token; ++i)
        snprintf(s->auth + 7 + 2 * i, 3, "%02x", token[i]);
    return true;
}

Drop *drop_start(const char *ip, unsigned short port, const char *root) {
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(port)};
    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1 || addr.sin_addr.s_addr == INADDR_ANY) return NULL;
    Drop *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    atomic_init(&s->stop, false);
    for (size_t i = 0; i < CLIENTS; ++i) s->clients[i].fd = -1;
    s->dir = inbox_open(root, &s->state.recovered);
    s->listener = socket(AF_INET, SOCK_STREAM, 0);
    if (s->dir < 0 || s->listener < 0 || !nonblocking(s->listener) || !credentials(s)) goto fail;
    int yes = 1;
    setsockopt(s->listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    if (bind(s->listener, (struct sockaddr *)&addr, sizeof addr) < 0) {
        /* Some firmware reserves low ports for system services. */
        if (!port || (errno != EADDRINUSE && errno != EACCES && errno != EPERM)) goto fail;
        addr.sin_port = 0;
        if (bind(s->listener, (struct sockaddr *)&addr, sizeof addr) < 0) goto fail;
    }
    socklen_t len = sizeof addr;
    if (listen(s->listener, CLIENTS) || getsockname(s->listener, (struct sockaddr *)&addr, &len)) goto fail;
    port = ntohs(addr.sin_port);
    s->default_port = port == DROP_HTTP_PORT;
    if (s->default_port) snprintf(s->state.host, sizeof s->state.host, "%s", ip);
    else snprintf(s->state.host, sizeof s->state.host, "%s:%u", ip, port);
    snprintf(s->origin, sizeof s->origin, "http://%s", s->state.host);
    if (pthread_mutex_init(&s->lock, NULL)) goto fail;
    if (!pthread_create(&s->thread, NULL, serve, s)) return s;
    pthread_mutex_destroy(&s->lock);
fail:
    if (s->listener >= 0) close(s->listener);
    if (s->dir >= 0) close(s->dir);
    free(s);
    return NULL;
}

DropState drop_state(Drop *s, SavedBook notify) {
    pthread_mutex_lock(&s->lock);
    DropState state = s->state;
    size_t n = notify ? s->count : 0;
    pthread_mutex_unlock(&s->lock);
    /* Only the worker appends; only this caller consumes entries. Don't
       hold the lock during calls into InkView. */
    for (size_t i = 0; i < n; ++i) notify(s->pending[i]);
    if (n) {
        pthread_mutex_lock(&s->lock);
        s->count -= n;
        memmove(s->pending, s->pending + n, sizeof *s->pending * s->count);
        pthread_mutex_unlock(&s->lock);
    }
    return state;
}

unsigned drop_stop(Drop *s, SavedBook notify) {
    if (!s) return 0;
    atomic_store(&s->stop, true);
    pthread_join(s->thread, NULL);
    unsigned saved = drop_state(s, notify).saved;
    close(s->dir);
    pthread_mutex_destroy(&s->lock);
    free(s);
    return saved;
}
