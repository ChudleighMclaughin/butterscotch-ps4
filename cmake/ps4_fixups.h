// Force-included before every PS4 source file (see ps4.cmake).
// OpenOrbis v0.5.4 declares mode_t as 32 bits, but the PS4 kernel's struct stat uses 16, so every
// stat() field after st_mode would be read 8 bytes off. Defining it first fixes the layout.
// Found by the Ship of Harkinian PS4 port (docs/TECHNICAL.md there).
#ifndef PS4_FIXUPS_H
#define PS4_FIXUPS_H
typedef unsigned short mode_t;
#define __DEFINED_mode_t
#endif
