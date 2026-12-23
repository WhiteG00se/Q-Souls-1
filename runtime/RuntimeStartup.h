#pragma once
#include <windows.h>
#include <stdint.h>

// The game raises this menu flag while its title screen is open, and clears it for the load menu and loading.
enum { TitleMenuFlag = 0x30 + 0x14 * 4 };

extern uintptr_t cameraGlobal, optionsGlobal, titleMenuGlobal;
BOOL gameplayLoaded(void);
BOOL titleMenuOpen(void);
void **findImportInImage(BYTE *base, const char *library, const char *name);
void **findImport(const char *library, const char *name);
BOOL replaceImport(void **slot, void *replacement);
