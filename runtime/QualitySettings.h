#pragma once
#include <windows.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
DWORD initializeQualitySettings(const wchar_t *root, void (*log)(const char *));
void setQualityOverlay(BOOL (*text)(char *, size_t));
void setQualityFrame(void (*frame)(HWND, BOOL));
BOOL qualityCapture(void);
void qualityTick(void);
// Held buttons: up, down, left, right, back, 100 down, 100 up, confirm.
unsigned qualityButtons(void);
extern volatile LONG levelCap, eldenRingInputs;
int playerLevel(void);
int lowerLevel(int cap, BOOL apply);
BOOL qualityInputHealthy(void);
DWORD initializeQualityInput(void);
#ifdef __cplusplus
}
#endif
