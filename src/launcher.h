#ifndef POCKETDROP_LAUNCHER_H
#define POCKETDROP_LAUNCHER_H

#include <stdbool.h>

/* True only on the launch that added our shortcut to Applications > General. */
bool install_menu_icon(const char *root);

#endif
