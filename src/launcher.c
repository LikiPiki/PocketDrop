#include "launcher.h"
#include "logo.h"
#include "json.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define APP "PocketDrop.app"
#define APP_PATH "/mnt/ext1/applications/" APP
#define ID "U_pocketdrop" /* Same ID as PB Community Market. */
#define AUTO_ID "UR_PocketDrop"
#define ICON "pocketdrop.bmp"
#define FOCUSED "pocketdrop_f.bmp"
#define ICON_DIR "applications/icons/"
#define VIEW "view.json"
#define BACKUP VIEW ".pocketdrop.bak"
#define MAX_VIEW (256 * 1024)

/* The launcher expects an absolute executable path but storage-relative icon objects. */
static const char entry[] = ",\"" ID "\":{\"path\":\"" APP_PATH "\",\"title\":\"PocketDrop\","
    "\"icon\":{\"path\":\"" ICON_DIR ICON "\"},\"focused_icon\":{\"path\":\"" ICON_DIR FOCUSED "\"}}";

enum { SIZE = 100, PIXELS = 54 + 256 * 4, BMP_SIZE = PIXELS + SIZE * SIZE };

/* Bottom-up 8-bit grayscale BMP. At 100 px each row is already DWORD aligned. */
static void bitmap(unsigned char *bmp) {
    memset(bmp, 0, BMP_SIZE);
    bmp[0] = 'B'; bmp[1] = 'M';
    bmp[2] = BMP_SIZE & 255; bmp[3] = BMP_SIZE >> 8;
    bmp[10] = PIXELS & 255; bmp[11] = PIXELS >> 8;
    bmp[14] = 40; bmp[18] = SIZE; bmp[22] = SIZE;
    bmp[26] = 1; bmp[28] = 8;
    for (int i = 0; i < 256; i++) memset(bmp + 54 + 4 * i, i, 3);
    memset(bmp + PIXELS, 255, SIZE * SIZE);
    for (size_t i = 0; i < sizeof logo / sizeof *logo; i++) {
        LogoRect r = logo[i];
        for (int y = r.y0; y < r.y1; y++)
            memset(bmp + PIXELS + (SIZE - 1 - y) * SIZE + r.x0, 0, r.x1 - r.x0);
    }
}

/* Splice only our two entries. Re-serializing someone else's desktop can lose
   formatting, escape sequences and precision in unrelated firmware settings. */
typedef struct { const char *begin, *end, *text; } Edit;
typedef struct json Json;

static Edit append(Json container, const char *comma_item) {
    const char *at = json_raw(container) + json_raw_length(container) - 1;
    while (strchr(" \t\r\n", at[-1])) at--;
    return (Edit){at, at, comma_item + !json_exists(json_first(container))};
}

static bool equal(Json v, const char *str) {
    return json_type(v) == JSON_STRING && !json_string_compare(v, str);
}

/* Only supersede a plain firmware shortcut, never a user's custom launcher. */
static bool automatic(Json app) {
    Json path = json_object_get(app, "path");
    if (!equal(path, APP_PATH) && !equal(path, "applications/" APP)) return false;
    for (Json key = json_first(app); json_exists(key); key = json_next(json_next(key))) {
        if (equal(key, "path")) continue;
        if (!equal(key, "title") || (!equal(json_next(key), "PocketDrop") &&
                                    !equal(json_next(key), "@PocketDrop"))) return false;
    }
    return true;
}

static Edit replace(Json first, Json last, const char *text) {
    return (Edit){json_raw(first), json_raw(last) + json_raw_length(last), text};
}

static bool plan(const char *data, Edit edits[2]) {
    if (!json_valid(data)) return false;
    Json apps = json_get(data, "applications"), groups = json_get(data, "view.groups");
    if (json_type(apps) != JSON_OBJECT || json_type(groups) != JSON_ARRAY) return false;
    Json stock = {0}, tile = {0}, target = {0};
    for (Json key = json_first(apps); json_exists(key); key = json_next(json_next(key))) {
        Json app = json_next(key), path = json_object_get(app, "path");
        if (equal(key, AUTO_ID)) {
            if (json_exists(stock) || !automatic(app)) return false;
            stock = key;
        } else if (equal(path, APP_PATH) || equal(path, "applications/" APP) ||
                   equal(key, ID) || equal(key, "U_PocketDrop")) {
            return false;
        }
    }
    for (Json g = json_first(groups); json_exists(g); g = json_next(g)) {
        Json list = json_object_get(g, "apps"), title = json_object_get(g, "title");
        if (json_type(title) != JSON_STRING) return false;
        if (json_exists(list) && json_type(list) != JSON_ARRAY) return false;
        if (equal(title, "@General")) {
            if (json_exists(target)) return false;
            target = g;
        }
        for (Json item = json_first(list); json_exists(item); item = json_next(item)) {
            if (json_type(item) != JSON_STRING || equal(item, ID) || equal(item, "U_PocketDrop")) return false;
            if (!equal(item, AUTO_ID)) continue;
            if (json_exists(tile) || !equal(title, "@General")) return false;
            tile = item;
        }
    }
    if (!json_exists(target)) return false;
    edits[0] = json_exists(stock) ? replace(stock, json_next(stock), entry + 1) : append(apps, entry);
    Json list = json_object_get(target, "apps");
    if (json_exists(tile)) edits[1] = replace(tile, tile, "\"" ID "\"");
    else if (json_exists(list)) edits[1] = append(list, ",\"" ID "\"");
    else edits[1] = append(target, ",\"apps\":[\"" ID "\"]");
    return true;
}

static char *patched(const char *data, Edit a, Edit b) {
    if (b.begin < a.begin) { Edit swap = a; a = b; b = swap; }
    size_t size = strlen(data) + strlen(a.text) + strlen(b.text) + 1;
    char *result = malloc(size);
    if (!result) return NULL;
    int n = snprintf(result, size, "%.*s%s%.*s%s%s", (int)(a.begin - data), data,
                     a.text, (int)(b.begin - a.end), a.end, b.text, b.end);
    if (n < 0 || (size_t)n >= size || n > MAX_VIEW) { free(result); return NULL; }
    return result;
}

static char *read_file(int dir, const char *name, size_t *len) {
    int fd = openat(dir, name, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return NULL;
    struct stat st;
    char *data = NULL;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= MAX_VIEW) {
        *len = (size_t)st.st_size;
        data = malloc(*len + 1);
        if (data && read(fd, data, *len + 1) != st.st_size) { free(data); data = NULL; }
        if (data) data[*len] = 0;
    }
    close(fd);
    return data;
}

static bool same_file(int dir, const char *name, const void *bytes, size_t len) {
    size_t size;
    char *data = read_file(dir, name, &size);
    bool same = data && size == len && !memcmp(data, bytes, len);
    free(data);
    return same;
}

static bool create_file(int dir, const char *name, const void *data, size_t len) {
    int fd = openat(dir, name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    bool ok = write(fd, data, len) == (ssize_t)len && !fsync(fd);
    if (close(fd)) ok = false;
    if (!ok) unlinkat(dir, name, 0);
    return ok;
}

static bool sync_dir(int dir) {
    return !fsync(dir) || errno == EINVAL || errno == EOPNOTSUPP;
}

static bool icons(int apps) {
    if (mkdirat(apps, "icons", 0755) && errno != EEXIST) return false;
    int dir = openat(apps, "icons", O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (dir < 0) return false;
    unsigned char bmp[BMP_SIZE];
    bitmap(bmp);
    const char *names[] = {ICON, FOCUSED};
    bool ok = true;
    for (int i = 0; i < 2; i++) {
        if (i) for (int p = PIXELS; p < BMP_SIZE; p++) bmp[p] = 255 - bmp[p];
        if (!same_file(dir, names[i], bmp, sizeof bmp) && !create_file(dir, names[i], bmp, sizeof bmp)) {
            ok = false;
            break;
        }
    }
    ok = ok && sync_dir(dir) && sync_dir(apps);
    close(dir);
    return ok;
}

static bool install(int dir, int apps) {
    /* A backup marks an earlier install, even if the user later reset or moved the tile. */
    struct stat st;
    if (!fstatat(dir, BACKUP, &st, AT_SYMLINK_NOFOLLOW) || errno != ENOENT) return false;
    size_t len;
    char *data = read_file(dir, VIEW, &len), *next = NULL;
    bool installed = false;
    Edit edits[2];
    if (!data || strlen(data) != len || !plan(data, edits)) goto done;
    next = patched(data, edits[0], edits[1]);
    if (!next || !json_valid(next) || !icons(apps)) goto done;

    /* Commit only after the backup and both icons are durable. Recheck the
       original in case a launcher or another installer changed it meanwhile. */
    const char *tmp = ".pocketdrop-view.tmp";
    if (!create_file(dir, tmp, next, strlen(next))) goto done;
    if (!create_file(dir, BACKUP, data, len)) {
        unlinkat(dir, tmp, 0);
        goto done;
    }
    if (!sync_dir(dir) || !same_file(dir, VIEW, data, len) || renameat(dir, tmp, dir, VIEW)) {
        unlinkat(dir, BACKUP, 0);
        unlinkat(dir, tmp, 0);
        goto done;
    }
    sync_dir(dir);
    installed = true;
done:
    free(data);
    free(next);
    return installed;
}

static int subdir(int parent, const char *name) {
    if (parent < 0) return -1;
    int child = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    close(parent);
    return child;
}

bool install_menu_icon(const char *root) {
    int storage = open(root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (storage < 0) return false;
    int apps = subdir(dup(storage), "applications");
    int dir = subdir(subdir(subdir(storage, "system"), "config"), "desktop");
    struct stat st;
    bool result = false;
    if (dir >= 0 && apps >= 0 && !fstatat(apps, APP, &st, AT_SYMLINK_NOFOLLOW) &&
        S_ISREG(st.st_mode) && st.st_size > 0 && !flock(dir, LOCK_EX | LOCK_NB))
        result = install(dir, apps);
    if (dir >= 0) close(dir);
    if (apps >= 0) close(apps);
    return result;
}
