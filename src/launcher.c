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

static Edit erase(Json first, Json last) {
    const char *start = json_raw(first), *end = json_raw(last) + json_raw_length(last);
    const char *prev = start;
    while (strchr(" \t\r\n", prev[-1])) prev--;
    if (prev[-1] == ',') start = prev - 1;
    else if (json_exists(json_next(last))) {
        while (strchr(" \t\r\n", *end)) end++;
        if (*end == ',') end++;
    }
    return (Edit){start, end, ""};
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

static MenuIcon inspect(const char *data, Edit edits[2]) {
    if (!json_valid(data)) return MENU_ERROR;
    Json apps = json_get(data, "applications"), groups = json_get(data, "view.groups");
    if (json_type(apps) != JSON_OBJECT || json_type(groups) != JSON_ARRAY) return MENU_ERROR;
    Json own = {0}, stock = {0}, tile = {0}, target = {0};
    for (Json key = json_first(apps); json_exists(key); key = json_next(json_next(key))) {
        Json app = json_next(key), path = json_object_get(app, "path");
        if (equal(key, ID)) {
            if (json_exists(own) || !equal(path, APP_PATH) || !equal(json_object_get(app, "title"), "PocketDrop") ||
                !equal(json_object_get(json_object_get(app, "icon"), "path"), ICON_DIR ICON) ||
                !equal(json_object_get(json_object_get(app, "focused_icon"), "path"), ICON_DIR FOCUSED))
                return MENU_MANAGED;
            own = key;
        } else if (equal(key, AUTO_ID)) {
            if (json_exists(stock) || !automatic(app)) return MENU_MANAGED;
            stock = key;
        } else if (equal(path, APP_PATH) || equal(path, "applications/" APP) ||
                   equal(key, "U_PocketDrop")) {
            return MENU_MANAGED;
        }
    }
    for (Json g = json_first(groups); json_exists(g); g = json_next(g)) {
        Json list = json_object_get(g, "apps"), title = json_object_get(g, "title");
        if (json_type(title) != JSON_STRING) return MENU_ERROR;
        if (!json_exists(list)) continue;
        if (json_type(list) != JSON_ARRAY) return MENU_ERROR;
        if (!json_exists(target) || equal(title, "@General")) target = list;
        for (Json item = json_first(list); json_exists(item); item = json_next(item)) {
            if (json_type(item) != JSON_STRING) return MENU_ERROR;
            if (equal(item, "U_PocketDrop")) return MENU_MANAGED;
            if (!equal(item, ID) && !equal(item, AUTO_ID)) continue;
            if (json_exists(tile)) return MENU_MANAGED;
            tile = item;
        }
    }
    if (!json_exists(target)) return MENU_ERROR;
    if (json_exists(own) != equal(tile, ID)) return MENU_MANAGED;
    if (json_exists(own)) {
        if (json_exists(stock)) return MENU_MANAGED;
        edits[0] = erase(own, json_next(own));
        edits[1] = erase(tile, tile);
        return MENU_BOOK;
    }
    edits[0] = json_exists(stock) ? replace(stock, json_next(stock), entry + 1) : append(apps, entry);
    edits[1] = json_exists(tile) ? replace(tile, tile, "\"" ID "\"") : append(target, ",\"" ID "\"");
    return MENU_DEFAULT;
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

static bool icons(int apps, bool install) {
    if (install && mkdirat(apps, "icons", 0755) && errno != EEXIST) return false;
    int dir = openat(apps, "icons", O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (dir < 0) return false;
    unsigned char bmp[BMP_SIZE];
    bitmap(bmp);
    const char *names[] = {ICON, FOCUSED};
    bool ok = true;
    for (int i = 0; i < 2; i++) {
        if (i) for (int p = PIXELS; p < BMP_SIZE; p++) bmp[p] = 255 - bmp[p];
        bool same = same_file(dir, names[i], bmp, sizeof bmp);
        if (install && !same && !create_file(dir, names[i], bmp, sizeof bmp)) { ok = false; break; }
        if (!install && same) unlinkat(dir, names[i], 0);
    }
    ok = ok && sync_dir(dir) && sync_dir(apps);
    close(dir);
    return ok;
}

static bool backup(int dir, const char *data, size_t len) {
    if (create_file(dir, BACKUP, data, len)) return sync_dir(dir);
    if (errno != EEXIST) return false;
    size_t size;
    char *original = read_file(dir, BACKUP, &size);
    bool ok = original && json_validn(original, size);
    free(original);
    return ok;
}

static MenuIcon change(int dir, int apps, MenuAction action) {
    size_t len;
    char *data = read_file(dir, VIEW, &len), *next = NULL;
    MenuIcon state = MENU_ERROR;
    Edit edits[2];
    if (!data || strlen(data) != len) goto done;
    state = inspect(data, edits);
    if (action == MENU_CHECK || state == MENU_MANAGED || state == MENU_ERROR) goto done;
    MenuIcon desired = action == MENU_INSTALL ? MENU_BOOK : MENU_DEFAULT;
    if (state == desired) goto done;
    state = MENU_ERROR;
    next = patched(data, edits[0], edits[1]);
    if (!next || inspect(next, edits) != desired || !backup(dir, data, len)) goto done;
    if (action == MENU_INSTALL && !icons(apps, true)) goto done;

    /* Commit only after the backup and both icons are durable. Recheck the
       original in case a launcher or another installer changed it meanwhile. */
    const char *tmp = ".pocketdrop-view.tmp";
    if (!create_file(dir, tmp, next, strlen(next))) goto done;
    if (!same_file(dir, VIEW, data, len) || renameat(dir, tmp, dir, VIEW)) {
        unlinkat(dir, tmp, 0);
        goto done;
    }
    state = desired;
    if (sync_dir(dir) && action == MENU_REMOVE) icons(apps, false);
done:
    free(data);
    free(next);
    return state;
}

static int subdir(int parent, const char *name) {
    if (parent < 0) return -1;
    int child = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    close(parent);
    return child;
}

MenuIcon menu_icon(const char *root, MenuAction action) {
    int storage = open(root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (storage < 0) return MENU_ERROR;
    int apps = subdir(dup(storage), "applications");
    int dir = subdir(subdir(subdir(storage, "system"), "config"), "desktop");
    struct stat st;
    MenuIcon result = MENU_ERROR;
    if (dir >= 0 && apps >= 0 && !fstatat(apps, APP, &st, AT_SYMLINK_NOFOLLOW) &&
        S_ISREG(st.st_mode) && st.st_size > 0 && !flock(dir, LOCK_EX | LOCK_NB))
        result = change(dir, apps, action);
    if (dir >= 0) close(dir);
    if (apps >= 0) close(apps);
    return result;
}
