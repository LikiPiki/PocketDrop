#include "launcher.h"

#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    puts(install_menu_icon(argv[1]) ? "installed" : "skipped");
    return 0;
}
