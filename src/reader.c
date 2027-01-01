#include <inkview.h>

#include "books.h"
#include "qrcodegen.h"
#include "server.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <spawn.h>
#include <sys/wait.h>

static Drop *server;
static DropState state;
static char address[INET_ADDRSTRLEN];
static int w, h, ticks;
static bool closing, off_failed;
static enum { NONE_PRESSED, MAIN_PRESSED, CLOSE_PRESSED } pressed;
static const char *notice;
static ifont *title, *body, *small, *bold;

/* Exported by InkView since 5.8, but first declared in the 6.11 header. */
extern int GetWiFiPowerStatus(void) __attribute__((weak));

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

static void label(ifont *font, int top, int height, const char *text, int color) {
    if (!font) return;
    SetFont(font, color);
    DrawTextRect(w / 32, y(top), w - w / 16, y(height), text,
                 ALIGN_CENTER | VALIGN_MIDDLE | DOTS);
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
    if (state.receiving) snprintf(line, sizeof line, "Принимаю книгу…");
    else if (state.saved) snprintf(line, sizeof line, "Сохранено в Books/Inbox: %u", state.saved);
    else if (state.recovered) snprintf(line, sizeof line, "Восстановлено в Books/Inbox: %u", state.recovered);
    else snprintf(line, sizeof line, "Жду книги…");
    FillArea(0, y(712), w, y(80), WHITE);
    label(body, 712, 80, line, BLACK);
}

static void welcome(void) {
    int u = (w < h ? w : h) / 20;
    int x = w / 2 - 2 * u, top = y(178);
    FillArea(x, top, 4 * u, 4 * u, BLACK);
    FillArea(x + u / 4, top + 3 * u, 4 * u - u / 4, u / 2, WHITE);
    FillArea(x + u, top, u, 2 * u, WHITE);
    label(title, 395, 80, "Книги по Wi-Fi", BLACK);
    label(body, 500, 60, "Подключите ридер и телефон или компьютер", BLACK);
    label(body, 550, 60, "к одной сети Wi-Fi.", BLACK);
    label(small, 645, 100, notice ? notice : "Книги сохранятся в Books/Inbox", BLACK);
}

static void redraw(void) {
    layout();
    ClearScreen();
    label(bold, 18, 70, "PocketDrop", BLACK);
    if (off_failed) {
        label(title, 335, 85, "Приём завершён", BLACK);
        label(body, 460, 110, "Не удалось подтвердить выключение Wi-Fi.", BLACK);
        label(small, 590, 110, "Можно повторить или выключить Wi-Fi в настройках.", BLACK);
    } else if (server) {
        char url[64], pin[32];
        snprintf(url, sizeof url, "http://%s/#%s", state.host, state.pin);
        qr_code(url);
        label(small, 500, 55, "Отсканируйте QR или откройте в браузере:", BLACK);
        snprintf(url, sizeof url, "http://%s", state.host);
        label(bold, 552, 64, url, BLACK);
        snprintf(pin, sizeof pin, "Код: %s", state.pin);
        label(bold, 622, 65, pin, BLACK);
        status_line();
    } else {
        welcome();
    }
    FillArea(w / 10, y(810), w * 8 / 10, y(95), BLACK);
    label(bold, 810, 95, off_failed ? "Повторить" : server ? "Выйти" : "Начать приём", WHITE);
    label(small, 915, 65, server ? "Wi-Fi выключится при выходе или через 3 мин простоя" : "Закрыть", BLACK);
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
        notice = next.status == DROP_STOPPED ? "Приём завершён. Начните новый сеанс." : "Связь потеряна. Проверьте Wi-Fi.";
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
    if (server || off_failed) { finish(true); return; }
    if (!wifi_address(address)) {
        notice = "Нет локального адреса. Включите Wi-Fi и повторите.";
    } else if (!(server = drop_start(address, 8080, FLASHDIR))) {
        notice = "Не удалось начать приём. Проверьте сеть и память.";
    } else {
        notice = NULL;
        state = drop_state(server, saved);
        if (state.recovered) SendEventTo(OTHERTASKS, EVT_STARTSCAN, 0, 0);
        ticks = 0;
        keep_awake();
        SetHardTimer("PocketDrop", tick, 500);
    }
    redraw();
}

static bool on_button(int x, int py) {
    return x >= w / 10 && x <= w * 9 / 10 && py >= y(810) && py <= y(905);
}

static int handle(int type, int a, int b) {
    if (closing && type != EVT_EXIT) return 0;
    switch (type) {
    case EVT_INIT:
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
        pressed = on_button(a, b) ? MAIN_PRESSED :
                  (!server && b >= y(915) ? CLOSE_PRESSED : NONE_PRESSED);
        return 1;
    case EVT_POINTERCANCEL:
        pressed = NONE_PRESSED;
        return 1;
    case EVT_POINTERUP: {
        bool click = pressed == MAIN_PRESSED && on_button(a, b);
        bool exit_button = pressed == CLOSE_PRESSED && !server && b >= y(915);
        pressed = NONE_PRESSED;
        if (click) activate();
        else if (exit_button) finish(false);
        return 1;
    }
    case EVT_KEYPRESS:
        if (a == IV_KEY_OK) { activate(); return 1; }
        if (a == IV_KEY_BACK) { finish(false); return 1; }
        if (a == IV_KEY_HOME) finish(false);
        if (a == IV_KEY_POWER) stop();
        return 0;
    case EVT_NET_DISCONNECTED:
        if (server) {
            stop();
            notice = "Связь потеряна. Проверьте Wi-Fi.";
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
