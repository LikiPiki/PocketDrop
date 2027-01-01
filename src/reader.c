#include <inkview.h>

#include "books.h"
#include "launcher.h"
#include "logo.h"
#include "qrcodegen.h"
#include "server.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <spawn.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/wait.h>

typedef enum { NONE_PRESSED, MAIN_PRESSED, CLOSE_PRESSED, BOOK_PRESSED, RU_PRESSED, EN_PRESSED } Button;
typedef struct { int x, y, width, height; } Rect;

static Drop *server;
static DropState state;
static char address[INET_ADDRSTRLEN];
static int w, h, ticks;
static bool closing, off_failed, english;
static Button pressed;
static MenuAction menu_action;
static enum { WELCOME, NO_ADDRESS, START_FAILED, STOPPED, LOST_WIFI,
              MENU_CHANGED, MENU_IN_USE, MENU_FAILED } notice;
static ifont *title, *body, *small, *bold;

/* Exported by InkView since 5.8, but first declared in the 6.11 header. */
extern int GetWiFiPowerStatus(void) __attribute__((weak));

static const char *tr(const char *ru, const char *en) {
    return english ? en : ru;
}

#define LANGUAGE_FILE CONFIGPATH "/PocketDrop.lang"

static void load_language(void) {
    const char *lang = currentLang();
    english = lang && *lang && strncasecmp(lang, "ru", 2);
    int fd = open(LANGUAGE_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return;
    char code[3];
    if (read(fd, code, sizeof code) == 2) {
        if (!memcmp(code, "ru", 2)) english = false;
        if (!memcmp(code, "en", 2)) english = true;
    }
    close(fd);
}

static void set_language(bool en) {
    english = en;
    int fd = open(LANGUAGE_FILE, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return; /* Keep the choice for this session on read-only storage. */
    (void)write(fd, tr("ru", "en"), 2);
    close(fd);
}

static bool wifi_device(const char *name) {
    return !strcmp(name, "eth0") || !strncmp(name, "wlan", 4) || !strcmp(name, "mlan0");
}

/* DHCP can succeed even when PocketBook's internet check fails. The Era
   Lite calls its Wi-Fi interface eth0. Never fall back to a wildcard bind. */
static bool wifi_address(char out[INET_ADDRSTRLEN]) {
    struct ifaddrs *list;
    if (getifaddrs(&list)) return false;
    bool found = false;
    for (struct ifaddrs *p = list; p; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET || !(p->ifa_flags & IFF_UP)) continue;
        if (!wifi_device(p->ifa_name)) continue;
        struct in_addr ip = ((struct sockaddr_in *)p->ifa_addr)->sin_addr;
        uint32_t v = ntohl(ip.s_addr);
        if ((v >> 24) != 10 && (v >> 20) != 0xac1 && (v >> 16) != 0xc0a8) continue;
        found = inet_ntop(AF_INET, &ip, out, INET_ADDRSTRLEN) != NULL;
        if (found) break;
    }
    freeifaddrs(list);
    return found;
}

static void saved(const char *name) {
    char path[sizeof(FLASHDIR "/" INBOX "/") + NAME_LIMIT];
    snprintf(path, sizeof path, FLASHDIR "/" INBOX "/%s", name);
    BookPreparing(path);
    BookReady(path);
}

/* InkView's NetDisconnect/WiFiPower call these commands synchronously.
   Launch them directly so a stalled netagent cannot block Exit forever. */
static bool netagent(char *command, char *option) {
    extern char **environ;
    char *args[] = {"/ebrmain/bin/netagent", command, option, NULL};
    pid_t pid;
    if (posix_spawn(&pid, args[0], NULL, NULL, args, environ)) return false;
    for (int i = 0; i < 40; ++i) {
        int status;
        pid_t rc = waitpid(pid, &status, WNOHANG);
        if (rc == pid) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (rc < 0 && errno != EINTR) return false;
        usleep(20000);
    }
    /* A resident system service belongs to the firmware. Don't kill it. */
    return false;
}

static bool wifi_is_off(bool command_ok) {
    int power = GetWiFiPowerStatus ? GetWiFiPowerStatus() : -1;
    if (power > 0) return false;
    struct ifaddrs *list;
    if (getifaddrs(&list)) return power == 0;
    bool up = false;
    for (struct ifaddrs *p = list; p; p = p->ifa_next)
        if (wifi_device(p->ifa_name) && (p->ifa_flags & IFF_UP)) up = true;
    freeifaddrs(list);
    return !up && (power == 0 || command_ok);
}

static bool power_down(void) {
    netagent("disconnect", NULL);
    netagent("net", "off");
    bool ok = netagent("wifi", "off");
    for (int i = 0; i < 10; ++i) {
        if (wifi_is_off(ok)) return true;
        usleep(100000);
    }
    return wifi_is_off(ok);
}

static void close_fonts(void) {
    if (title) CloseFont(title);
    if (bold) CloseFont(bold);
    if (body) CloseFont(body);
    if (small) CloseFont(small);
    title = bold = body = small = NULL;
}

static void layout(void) {
    int width = ScreenWidth(), height = ScreenHeight();
    if (w == width && h == height) return;
    close_fonts();
    w = width;
    h = height;
    int unit = (w < h ? w : h) / 32;
    title = OpenFont(DEFAULTFONTB, unit * 17 / 10, 1);
    bold = OpenFont(DEFAULTFONTB, unit * 5 / 4, 1);
    body = OpenFont(DEFAULTFONT, unit, 1);
    small = OpenFont(DEFAULTFONT, unit * 5 / 6, 1);
}

/* Positions are expressed in thousandths of the display height. */
static int y(int n) { return h * n / 1000; }

static void text_in(Rect r, ifont *font, const char *text, int color, int align) {
    if (!font) return;
    SetFont(font, color);
    DrawTextRect(r.x, r.y, r.width, r.height, text, align | VALIGN_MIDDLE | DOTS);
}

static void label(ifont *font, int top, int height, const char *text, int color) {
    text_in((Rect){w / 32, y(top), w - w / 16, y(height)}, font, text, color, ALIGN_CENTER);
}

static Rect bounds(Button button) {
    if (button == MAIN_PRESSED) return (Rect){w / 10, y(810), w * 8 / 10, y(95)};
    if (button == CLOSE_PRESSED) return (Rect){w / 10, y(915), w * 8 / 10, y(75)};
    if (button == BOOK_PRESSED) {
        int side = (w < h ? w : h) * 2 / 9;
        return (Rect){(w - side) / 2, y(253) - side / 2, side, side};
    }
    int width = (w < h ? w : h) / 9;
    int x = w - w / 10 - (button == RU_PRESSED ? 2 : 1) * width;
    return (Rect){x, y(24), width, y(58)};
}

static Button button_at(int x, int py) {
    for (Button b = MAIN_PRESSED; b <= EN_PRESSED; ++b) {
        if (b == BOOK_PRESSED && (server || off_failed || menu_action != MENU_CHECK)) continue;
        if ((b == CLOSE_PRESSED && server) || (b == RU_PRESSED && !english) ||
            (b == EN_PRESSED && english)) continue;
        Rect r = bounds(b);
        if (x >= r.x && x < r.x + r.width && py >= r.y && py < r.y + r.height) return b;
    }
    return NONE_PRESSED;
}

static void draw_button(Button b, bool down) {
    Rect r = bounds(b);
    if (b == BOOK_PRESSED) {
        FillArea(r.x, r.y, r.width, r.height, down ? BLACK : WHITE);
        /* Round edges rather than widths so neighbouring pixels stay joined. */
        for (size_t i = 0; i < sizeof logo / sizeof *logo; i++) {
            LogoRect block = logo[i];
            int x = (block.x0 * r.width + 50) / 100, y0 = (block.y0 * r.height + 50) / 100;
            int x1 = (block.x1 * r.width + 50) / 100, y1 = (block.y1 * r.height + 50) / 100;
            FillArea(r.x + x, r.y + y0, x1 - x, y1 - y0, down ? WHITE : BLACK);
        }
        return;
    }
    bool dark = b == MAIN_PRESSED || (b == RU_PRESSED && !english) || (b == EN_PRESSED && english);
    if (down) dark = !dark;
    const char *text;
    if (b == RU_PRESSED || b == EN_PRESSED) text = b == RU_PRESSED ? "RU" : "EN";
    else if (b == CLOSE_PRESSED) text = menu_action ? tr("Назад", "Back") : tr("Закрыть", "Close");
    else if (menu_action == MENU_INSTALL) text = tr("Установить значок", "Set icon");
    else if (menu_action == MENU_REMOVE) text = tr("Вернуть стандартный", "Restore default");
    else if (off_failed) text = tr("Повторить", "Retry");
    else text = server ? tr("Выйти", "Exit") : tr("Начать приём", "Start receiving");
    int border = b == CLOSE_PRESSED ? 0 : (w < h ? w : h) / 400 + 1;
    FillArea(r.x, r.y, r.width, r.height, BLACK);
    if (!dark) FillArea(r.x + border, r.y + border, r.width - 2 * border, r.height - 2 * border, WHITE);
    text_in(r, b == MAIN_PRESSED ? bold : small, text, dark ? WHITE : BLACK, ALIGN_CENTER);
}

/* Update only the touched button, once per change, even on a long press. */
static void press(Button next) {
    if (pressed == next) return;
    Button b = next == NONE_PRESSED ? pressed : next;
    pressed = next;
    Rect r = bounds(b);
    draw_button(b, next != NONE_PRESSED);
    PartialUpdateBW(r.x, r.y, r.width, r.height);
}

static void qr_code(const char *url) {
    uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(6)], qr[sizeof tmp];
    if (!qrcodegen_encodeText(url, tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 6, qrcodegen_Mask_AUTO, true))
        return;
    int n = qrcodegen_getSize(qr);
    int scale = (y(405) < w ? y(405) : w) / (n + 8); /* Four white modules on each side. */
    int left = (w - n * scale) / 2, top = y(305) - n * scale / 2;
    for (int row = 0; row < n; ++row) {
        for (int col = 0; col < n; ++col) {
            if (qrcodegen_getModule(qr, col, row))
                FillArea(left + col * scale, top + row * scale, scale, scale, BLACK);
        }
    }
}

static void status_line(void) {
    char line[96];
    const char *text;
    if (state.receiving) text = tr("Принимаю книгу…", "Receiving a book…");
    else if (state.saved || state.recovered) {
        const char *prefix = state.saved ? tr("Сохранено в Books/Inbox", "Saved to Books/Inbox") :
                                           tr("Восстановлено в Books/Inbox", "Recovered to Books/Inbox");
        snprintf(line, sizeof line, "%s: %u", prefix, state.saved ? state.saved : state.recovered);
        text = line;
    } else text = tr("Жду книги…", "Waiting for books…");
    FillArea(0, y(712), w, y(80), WHITE);
    label(body, 712, 80, text, BLACK);
}

static void welcome(void) {
    draw_button(BOOK_PRESSED, false);
    if (menu_action != MENU_CHECK) {
        label(title, 395, 80, tr("Значок в меню", "App icon"), BLACK);
        bool add = menu_action == MENU_INSTALL;
        label(body, 500, 60, add ? tr("Показать эту книгу в меню", "Show this book in the") :
                                    tr("Вернуть стандартный значок", "Restore the default icon"), BLACK);
        label(body, 550, 60, add ? tr("«Приложения»?", "Applications menu?") :
                                    tr("для PocketDrop?", "for PocketDrop?"), BLACK);
        label(small, 645, 100, tr("Затем перезагрузите ридер", "Restart the reader afterwards"), BLACK);
        return;
    }
    label(title, 395, 80, tr("Книги по Wi-Fi", "Books over Wi-Fi"), BLACK);
    label(body, 500, 60, tr("Подключите ридер и телефон или компьютер", "Connect your reader and phone or computer"), BLACK);
    label(body, 550, 60, tr("к одной сети Wi-Fi.", "to the same Wi-Fi network."), BLACK);
    const char *hint = tr("Книги сохранятся в Books/Inbox", "Books will be saved to Books/Inbox");
    if (notice == NO_ADDRESS) hint = tr("Нет локального адреса. Включите Wi-Fi и повторите.", "No local address. Turn on Wi-Fi and try again.");
    if (notice == START_FAILED) hint = tr("Не удалось начать приём. Проверьте сеть и память.", "Can’t start receiving. Check Wi-Fi and storage.");
    if (notice == STOPPED) hint = tr("Приём завершён. Начните новый сеанс.", "Session ended. Start a new one.");
    if (notice == LOST_WIFI) hint = tr("Связь потеряна. Проверьте Wi-Fi.", "Connection lost. Check Wi-Fi.");
    if (notice == MENU_CHANGED) hint = tr("Значок изменится после перезагрузки ридера", "Restart the reader to see the new icon");
    if (notice == MENU_IN_USE) hint = tr("Значок уже настроен вне PocketDrop", "The icon is managed outside PocketDrop");
    if (notice == MENU_FAILED) hint = tr("Не удалось изменить значок в меню", "Could not change the app icon");
    label(small, 645, 100, hint, BLACK);
}

static void redraw(void) {
    pressed = NONE_PRESSED;
    layout();
    ClearScreen();
    text_in((Rect){w / 10, y(18), w / 2, y(70)}, bold, "PocketDrop " POCKETDROP_VERSION, BLACK, ALIGN_LEFT);
    draw_button(RU_PRESSED, false);
    draw_button(EN_PRESSED, false);
    if (off_failed) {
        label(title, 335, 85, tr("Приём завершён", "Session ended"), BLACK);
        label(body, 460, 110, tr("Не удалось подтвердить выключение Wi-Fi.", "Couldn’t confirm that Wi-Fi is off."), BLACK);
        label(small, 590, 110, tr("Можно повторить или выключить Wi-Fi в настройках.", "Retry or turn off Wi-Fi in Settings."), BLACK);
    } else if (server) {
        char url[64], pin[32];
        snprintf(url, sizeof url, "http://%s/#%s", state.host, state.pin);
        qr_code(url);
        label(small, 500, 55, tr("Отсканируйте QR или откройте в браузере:", "Scan the QR code or open this address:"), BLACK);
        snprintf(url, sizeof url, "http://%s", state.host);
        label(bold, 552, 64, url, BLACK);
        snprintf(pin, sizeof pin, "%s: %s", tr("Код", "Code"), state.pin);
        label(bold, 622, 65, pin, BLACK);
        status_line();
    } else {
        welcome();
    }
    draw_button(MAIN_PRESSED, false);
    if (server) label(small, 915, 65, tr("Wi-Fi выключится при выходе или через 3 мин простоя",
                                         "Wi-Fi turns off on exit or after 3 min idle"), BLACK);
    else draw_button(CLOSE_PRESSED, false);
    FullUpdate();
}

static void tick(void);

static void stop(void) {
    pressed = NONE_PRESSED;
    if (!server) return;
    ClearTimer(tick);
    Drop *current = server;
    server = NULL;
    unsigned count = drop_stop(current, saved);
    state = (DropState){0};
    if (count) SendEventTo(OTHERTASKS, EVT_STARTSCAN, 0, 0);
}

static void finish(bool power_off) {
    if (closing) return;
    closing = true;
    if (power_off) {
        Rect r = bounds(MAIN_PRESSED);
        FillArea(r.x, r.y, r.width, r.height, BLACK);
        text_in(r, bold, tr("Выключаю Wi-Fi…", "Turning off Wi-Fi…"), WHITE, ALIGN_CENTER);
        PartialUpdateBW(r.x, r.y, r.width, r.height);
    }
    stop();
    if (power_off && !power_down()) {
        off_failed = true;
        closing = false;
        redraw();
        return;
    }
    CloseApp();
}

static void keep_awake(void) {
    NetMgrPing();
    BanSleep(30);
    PostponeTimedPoweroff();
}

static void tick(void) {
    if (!server) return;
    DropState next = drop_state(server, saved);
    if (next.status == DROP_IDLE_TIMEOUT) {
        finish(true);
        return;
    }
    char ip[INET_ADDRSTRLEN];
    if (next.status == DROP_STOPPED || (++ticks % 4 == 0 && (!wifi_address(ip) || strcmp(ip, address)))) {
        stop();
        notice = next.status == DROP_STOPPED ? STOPPED : LOST_WIFI;
        redraw();
        return;
    }
    if (ticks % 40 == 0) keep_awake();
    if (next.saved != state.saved || next.receiving != state.receiving) {
        state = next;
        status_line();
        PartialUpdate(0, y(712), w, y(80));
    }
    SetHardTimer("PocketDrop", tick, 500);
}

static void activate(void) {
    if (menu_action != MENU_CHECK) {
        MenuIcon icon = menu_icon(FLASHDIR, menu_action);
        notice = icon == MENU_ERROR ? MENU_FAILED : icon == MENU_MANAGED ? MENU_IN_USE : MENU_CHANGED;
        menu_action = MENU_CHECK;
        redraw();
        return;
    }
    if (server || off_failed) { finish(true); return; }
    if (!wifi_address(address)) {
        notice = NO_ADDRESS;
    } else if (!(server = drop_start(address, DROP_HTTP_PORT, FLASHDIR))) {
        notice = START_FAILED;
    } else {
        notice = WELCOME;
        state = drop_state(server, saved);
        if (state.recovered) SendEventTo(OTHERTASKS, EVT_STARTSCAN, 0, 0);
        ticks = 0;
        keep_awake();
        SetHardTimer("PocketDrop", tick, 500);
    }
    redraw();
}

static void back(void) {
    if (menu_action == MENU_CHECK) { finish(false); return; }
    menu_action = MENU_CHECK;
    redraw();
}

static int handle(int type, int a, int b) {
    if (closing && type != EVT_EXIT) return 0;
    switch (type) {
    case EVT_INIT:
        load_language();
        if (MultitaskingSupported()) SetActiveTask(GetCurrentTask(), 0);
        SetPanelType(PANEL_DISABLED);
        return 1;
    case EVT_SHOW:
    case EVT_REPAINT:
    case EVT_FOREGROUND:
        redraw();
        return 1;
    case EVT_ORIENTATION:
        SetOrientation(a);
        redraw();
        return 1;
    case EVT_POINTERDOWN:
        press(NONE_PRESSED);
        press(button_at(a, b));
        return 1;
    case EVT_POINTERMOVE:
    case EVT_POINTERDRAG:
        if (pressed != NONE_PRESSED && pressed != button_at(a, b)) press(NONE_PRESSED);
        return 1;
    case EVT_POINTERCANCEL:
        press(NONE_PRESSED);
        return 1;
    case EVT_POINTERUP: {
        if (pressed == NONE_PRESSED || pressed != button_at(a, b)) {
            press(NONE_PRESSED);
            return 1;
        }
        Button action = pressed;
        pressed = NONE_PRESSED;
        if (action == MAIN_PRESSED) activate();
        else if (action == CLOSE_PRESSED) back();
        else if (action == BOOK_PRESSED) {
            MenuIcon icon = menu_icon(FLASHDIR, MENU_CHECK);
            if (icon == MENU_DEFAULT) menu_action = MENU_INSTALL;
            else if (icon == MENU_BOOK) menu_action = MENU_REMOVE;
            else notice = icon == MENU_MANAGED ? MENU_IN_USE : MENU_FAILED;
            redraw();
        }
        else {
            set_language(action == EN_PRESSED);
            redraw();
        }
        return 1;
    }
    case EVT_KEYPRESS:
        if (a == IV_KEY_OK) { activate(); return 1; }
        if (a == IV_KEY_BACK) { back(); return 1; }
        if (a == IV_KEY_HOME) finish(false);
        if (a == IV_KEY_POWER) stop();
        return 0;
    case EVT_NET_DISCONNECTED:
        if (server) {
            stop();
            notice = LOST_WIFI;
            redraw();
        }
        return 0;
    case EVT_HIDE:
    case EVT_BACKGROUND:
        finish(false);
        return 0;
    case EVT_USBSTORE_IN:
        stop();
        return 0;
    case EVT_EXIT:
        stop();
        close_fonts();
        return 1;
    default:
        return 0;
    }
}

int main(void) {
    InkViewMain(handle);
    stop();
    return 0;
}
