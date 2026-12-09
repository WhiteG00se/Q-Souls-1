#pragma once
#include <windows.h>
#include <stdint.h>

extern uintptr_t cameraGlobal, optionsGlobal;
BOOL gameplayLoaded(void);
void **findImportInImage(BYTE *base, const char *library, const char *name);
void **findImport(const char *library, const char *name);
BOOL replaceImport(void **slot, void *replacement);
