#include "books.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif

/* The B288 kernel predates getrandom(). */
bool random_bytes(void *buf, size_t length) {
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    while (length) {
        ssize_t n = read(fd, buf, length);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        buf = (char *)buf + n;
        length -= (size_t)n;
    }
    close(fd);
    return length == 0;
}

static unsigned recover_ready(int dir);

int inbox_open(const char *root, unsigned *recovered) {
    const int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    int dir = open(root, flags);
    const char *parts[] = {"Books", "Inbox"};
    for (size_t i = 0; i < 2 && dir >= 0; ++i) {
        int next = -1;
        if (mkdirat(dir, parts[i], 0755) == 0 || errno == EEXIST)
            next = openat(dir, parts[i], flags);
        close(dir);
        dir = next;
    }
    if (dir < 0) return -1;
    /* A second app instance must not recover a live publication. */
    if (flock(dir, LOCK_EX | LOCK_NB)) {
        close(dir);
        return -1;
    }
    *recovered = recover_ready(dir);
    return dir;
}

static int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool utf8(const unsigned char *p) {
    while (*p) {
        unsigned lead = *p++;
        if (lead < 128) continue;
        if (lead < 0xc2 || lead > 0xf4) return false;
        int extra = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        unsigned code = lead & (0x3f >> extra);
        for (int i = 0; i < extra; i++) {
            if ((*p & 0xc0) != 0x80) return false;
            code = (code << 6) | (*p++ & 63);
        }
        if ((extra == 2 && code < 0x800) || (extra == 3 && code < 0x10000) ||
            (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff ||
            (code >= 0x202a && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069))
            return false;
    }
    return true;
}

static bool valid_name(const char *dest, size_t n) {
    if (!n || n > NAME_LIMIT || dest[0] == '.' || dest[0] == ' ' || !utf8((const unsigned char *)dest))
        return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = dest[i];
        if (c < 32 || c == 127 || strchr("/\\:*?\"<>|", c)) return false;
    }
    size_t stem = strcspn(dest, ".");
    if ((stem == 3 && (!strncasecmp(dest, "CON", 3) || !strncasecmp(dest, "PRN", 3) ||
                       !strncasecmp(dest, "AUX", 3) || !strncasecmp(dest, "NUL", 3))) ||
        (stem == 4 && (!strncasecmp(dest, "COM", 3) || !strncasecmp(dest, "LPT", 3)) &&
         dest[3] >= '1' && dest[3] <= '9')) return false;

    static const char *formats[] = {".epub", ".fb2", ".fb2.zip", ".pdf", ".djvu", ".djv", ".mobi", ".txt"};
    for (size_t i = 0; i < sizeof formats / sizeof *formats; ++i) {
        size_t len = strlen(formats[i]);
        if (n > len && !strcasecmp(dest + n - len, formats[i])) return true;
    }
    return false;
}

bool book_name(char dest[NAME_LIMIT + 1], const char *encoded, size_t length) {
    size_t n = 0;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = encoded[i];
        if (c == '%') {
            if (i + 2 >= length) return false;
            int a = hex(encoded[i + 1]), b = hex(encoded[i + 2]);
            if (a < 0 || b < 0) return false;
            c = (unsigned char)(a * 16 + b);
            i += 2;
        }
        if (n == NAME_LIMIT || !c) return false;
        dest[n++] = (char)c;
    }
    dest[n] = 0;
    return valid_name(dest, n);
}

static int storage_error(void) {
    if (errno == EEXIST) return 409;
    return errno == ENOSPC || errno == EDQUOT ? 507 : 500;
}

int book_begin(Book *book, int dir, size_t length) {
    struct stat st;
    if (fstatat(dir, book->name, &st, AT_SYMLINK_NOFOLLOW) == 0) return 409;
    if (errno != ENOENT) return storage_error();
    struct statvfs space;
    if (!fstatvfs(dir, &space) && space.f_frsize &&
        (uint64_t)space.f_bavail * space.f_frsize < length + 4U * 1024 * 1024) return 507;

    unsigned long long id;
    if (!random_bytes(&id, sizeof id)) return 500;
    snprintf(book->tmp, sizeof book->tmp, ".pocketdrop-%016llx.part", id);
    book->fd = openat(dir, book->tmp, O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL, 0644);
    return book->fd < 0 ? storage_error() : 0;
}

int book_write(Book *book, const char *data, size_t length) {
    while (length) {
        ssize_t n = write(book->fd, data, length);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return n == 0 ? 500 : storage_error();
        length -= (size_t)n;
        data += n;
    }
    return 0;
}

void book_cancel(Book *book, int dir) {
    if (book->fd < 0) return;
    close(book->fd);
    book->fd = -1;
    unlinkat(dir, book->tmp, 0);
}

static int sync_directory(int dir) {
    if (!fsync(dir) || errno == EINVAL || errno == EOPNOTSUPP) return 0;
    return storage_error();
}

/* Old VFAT lacks RENAME_NOREPLACE. Reserve the destination with O_EXCL and
   replace only our own empty slot, never a pre-existing book. */
static int reserve_and_move(int dir, const char *source, const char *dest) {
    int slot = openat(dir, dest, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0644);
    if (slot < 0) return storage_error();
    if (!close(slot) && !renameat(dir, source, dir, dest)) return 0;
    int error = storage_error();
    unlinkat(dir, dest, 0);
    return error;
}

/* A fully synced file doubles as its own recovery record. Only .ready
   entries are complete; a .part file must never be shown in the library. */
#define READY_PREFIX ".pd-"
#define READY_SUFFIX ".ready"

static unsigned recover_ready(int dir) {
    int fd = dup(dir);
    if (fd < 0) return 0;
    DIR *entries = fdopendir(fd);
    if (!entries) { close(fd); return 0; }
    unsigned count = 0;
    struct dirent *entry;
    while ((entry = readdir(entries))) {
        const char *src = entry->d_name;
        const size_t prefix = sizeof READY_PREFIX - 1, suffix = sizeof READY_SUFFIX - 1;
        size_t len = strlen(src);
        if (len <= prefix + suffix || len > NAME_LIMIT + prefix + suffix ||
            strncmp(src, READY_PREFIX, prefix) || strcmp(src + len - suffix, READY_SUFFIX)) continue;
        char name[NAME_LIMIT + 1];
        len -= prefix + suffix;
        memcpy(name, src + prefix, len);
        name[len] = 0;
        struct stat st;
        if (!valid_name(name, len) || fstatat(dir, src, &st, AT_SYMLINK_NOFOLLOW) ||
            !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > BOOK_LIMIT) continue;

        int rc = reserve_and_move(dir, src, name);
        /* Even a zero-length collision might belong to the owner. */
        for (int i = 1; rc == 409 && i <= 99; ++i) {
            char copy[NAME_LIMIT + 16];
            snprintf(copy, sizeof copy, "Recovered-%d-%s", i, name);
            rc = reserve_and_move(dir, src, copy);
        }
        if (!rc) ++count;
    }
    closedir(entries);
    if (count) sync_directory(dir);
    return count;
}

static int publish(const Book *book, int dir) {
#if defined(__linux__) && defined(SYS_renameat2) && !defined(TEST_OLD_FAT)
    if (syscall(SYS_renameat2, dir, book->tmp, dir, book->name, RENAME_NOREPLACE) == 0) return 0;
    if (errno != ENOSYS && errno != EINVAL && errno != EOPNOTSUPP) return storage_error();
#elif defined(__APPLE__) && !defined(TEST_OLD_FAT)
    if (!renameatx_np(dir, book->tmp, dir, book->name, RENAME_EXCL)) return 0;
    if (errno != ENOTSUP && errno != EINVAL) return storage_error();
#endif
    char ready[NAME_LIMIT + sizeof(READY_PREFIX READY_SUFFIX)];
    snprintf(ready, sizeof ready, READY_PREFIX "%s" READY_SUFFIX, book->name);
    /* Only the lock holder writes this private namespace. Don't reserve
       the journal itself with a zero-byte placeholder. */
    struct stat st;
    if (!fstatat(dir, ready, &st, AT_SYMLINK_NOFOLLOW)) return 500;
    if (errno != ENOENT || renameat(dir, book->tmp, dir, ready)) return storage_error();
    int error = sync_directory(dir);
    if (!error) error = reserve_and_move(dir, ready, book->name);
    if (error) unlinkat(dir, ready, 0);
    return error;
}

int book_commit(Book *book, int dir) {
    int error = fsync(book->fd) ? storage_error() : 0;
    if (close(book->fd) && !error) error = storage_error();
    book->fd = -1;
    if (!error) error = publish(book, dir);
    if (error) unlinkat(dir, book->tmp, 0);
    else error = sync_directory(dir);
    return error;
}
