#pragma once

#include <stdbool.h>
#include <stddef.h>

#define INBOX "Books/Inbox"
#define BOOK_LIMIT (512U * 1024 * 1024)
#define NAME_LIMIT 240

typedef struct {
    int fd;
    char tmp[48];
    char name[NAME_LIMIT + 1];
} Book;

bool random_bytes(void *buf, size_t length);
int inbox_open(const char *root, unsigned *recovered);
bool book_name(char dest[NAME_LIMIT + 1], const char *encoded, size_t length);
/* Storage operations return 0 on success or an HTTP error status. */
int book_begin(Book *book, int dir, size_t length);
int book_write(Book *book, const char *data, size_t length);
int book_commit(Book *book, int dir);
void book_cancel(Book *book, int dir);
