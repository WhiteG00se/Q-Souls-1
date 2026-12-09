#pragma once
#include <windows.h>

DWORD initializeTitleMusicPaths(const wchar_t *root);
void readStartupAudio(void);
BOOL titleOverlayVisible(void);
DWORD installTitleMusicHooks(void);
void logTitleMusicReady(void);
void logMessage(const char *message);
