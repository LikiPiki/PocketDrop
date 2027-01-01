#include "launcher.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    MenuAction action;
    if (!strcmp(argv[2], "check")) action = MENU_CHECK;
    else if (!strcmp(argv[2], "install")) action = MENU_INSTALL;
    else if (!strcmp(argv[2], "remove")) action = MENU_REMOVE;
    else return 2;
    const char *names[] = {"error", "default", "book", "managed"};
    puts(names[menu_icon(argv[1], action)]);
    return 0;
}
