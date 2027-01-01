#ifndef POCKETDROP_LAUNCHER_H
#define POCKETDROP_LAUNCHER_H

typedef enum { MENU_ERROR, MENU_DEFAULT, MENU_BOOK, MENU_MANAGED } MenuIcon;
typedef enum { MENU_CHECK, MENU_INSTALL, MENU_REMOVE } MenuAction;

/* Only MENU_INSTALL and MENU_REMOVE can modify the reader's Applications menu. */
MenuIcon menu_icon(const char *root, MenuAction action);

#endif
