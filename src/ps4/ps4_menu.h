#ifndef PS4_MENU_H
#define PS4_MENU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Settings from the touchpad menu, kept in /data/butterscotch/settings.txt.
typedef struct {
    bool swapConfirm;  // Circle confirms and Cross cancels, in the menus and in the game
    bool pixelPerfect; // scale the game by a whole number
} Ps4Settings;

extern Ps4Settings ps4Settings;

// menu.c
bool ps4PickGame(char* folder, size_t size); // starts the platform (false if it can't); picks a folder in /data/butterscotch
bool ps4PauseMenu(void);                     // at the end of a frame; true = leave the game for the game select

// backends/ps4.c
uint32_t ps4ReadPad(void); // DualShock 4 buttons, the left stick counted as the d-pad
void ps4Present(void);

#endif
