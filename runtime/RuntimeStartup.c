#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <ctype.h>
#include "TitleOverlay.h"
#include "ControllerHelper.h"
#include "IntroSkip.h"
#include "FallDamage.h"
#include "TitleMenu.h"
#include "QualitySettings.h"
#include "RuntimeStartup.h"
#include "TitleMusic.h"

static HMODULE self;
uintptr_t cameraGlobal, optionsGlobal, titleMenuGlobal;

// Camera pointer layout reference: JKAnderson/DSR-Gadget, DSROffsets.cs.
// Scan the installed executable instead of hard-coding a version-specific address.
static uintptr_t findCameraGlobal(void)
{
    const BYTE pattern[] = {0x48,0x8b,0x0d,0,0,0,0,0xe8,0,0,0,0,
        0x48,0x8b,0x4e,0x68,0x48,0x8b,0x05,0,0,0,0,0x48,0x89,0x48,0x60};
    const char mask[] = "xxx????x????xxxxxxx????xxxx";
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    uintptr_t found = 0;
    for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE *data = base + section->VirtualAddress;
        DWORD size = section->Misc.VirtualSize;
        for (size_t i = 0; i + sizeof(pattern) <= size; ++i) {
            size_t j = 0;
            for (; j < sizeof(pattern); ++j)
                if (mask[j] != '?' && data[i+j] != pattern[j]) break;
            if (j != sizeof(pattern)) continue;
            if (found) return 0; // Refuse ambiguous layouts.
            int32_t relative;
            memcpy(&relative, data + i + 3, sizeof(relative));
            found = (uintptr_t)(data + i + 7) + relative;
        }
    }
    return found;
}

// Identify the options getter by its adjacent +0x58/+0x68/+0x60 getters.
// Validate all three reference the same manager; the shorter pattern is ambiguous.
static uintptr_t findOptionsGlobal(void)
{
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    const BYTE prefix[] = {0x48, 0x8b, 0x05};
    const BYTE offsets[] = {0x58, 0x68, 0x60};
    uintptr_t found = 0;
    for (WORD n = 0; n < nt->FileHeader.NumberOfSections; ++n, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE *data = base + section->VirtualAddress;
        for (size_t i = 0; i + 76 <= section->Misc.VirtualSize; ++i) {
            uintptr_t target = 0;
            size_t j = 0;
            for (; j < 3; ++j) {
                BYTE *code = data + i + 32 * j;
                const BYTE suffix[] = {0x48, 0x8b, 0x40, offsets[j], 0xc3};
                if (memcmp(code, prefix, sizeof(prefix)) || memcmp(code + 7, suffix, sizeof(suffix))) break;
                int32_t displacement;
                memcpy(&displacement, code + 3, sizeof(displacement));
                uintptr_t current = (uintptr_t)(code + 7) + displacement;
                if (j && current != target) break;
                target = current;
            }
            if (j != 3) continue;
            if (found) return 0;
            found = target;
        }
    }
    return found;
}

BOOL gameplayLoaded(void)
{
    uintptr_t pointer = cameraGlobal;
    const size_t offsets[] = {0, 0x60, 0x60};
    for (size_t i = 0; i < sizeof(offsets) / sizeof(*offsets); ++i) {
        SIZE_T read;
        uintptr_t next = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), (void *)(pointer + offsets[i]),
                               &next, sizeof(next), &read) || read != sizeof(next) || !next)
            return FALSE;
        pointer = next;
    }
    return TRUE;
}

BOOL titleMenuOpen(void)
{
    SIZE_T read;
    uintptr_t manager = 0;
    DWORD open = 0;
    return ReadProcessMemory(GetCurrentProcess(), (void *)titleMenuGlobal, &manager, sizeof(manager), &read) && manager &&
           ReadProcessMemory(GetCurrentProcess(), (void *)(manager + TitleMenuFlag), &open, sizeof(open), &read) && open;
}

void **findImportInImage(BYTE *base, const char *library, const char *name)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return NULL;
    IMAGE_IMPORT_DESCRIPTOR *desc = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva);
    for (; desc->Name; ++desc) {
        if (_stricmp((char *)(base + desc->Name), library) != 0) continue;
        if (!desc->OriginalFirstThunk) return NULL;
        IMAGE_THUNK_DATA64 *names = (IMAGE_THUNK_DATA64 *)(base + desc->OriginalFirstThunk);
        IMAGE_THUNK_DATA64 *slots = (IMAGE_THUNK_DATA64 *)(base + desc->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *entry = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (strcmp((char *)entry->Name, name) == 0) return (void **)&slots->u1.Function;
        }
    }
    return NULL;
}

void **findImport(const char *library, const char *name)
{
    return findImportInImage((BYTE *)GetModuleHandleW(NULL), library, name);
}

BOOL replaceImport(void **slot, void *replacement)
{
    DWORD oldProtect, ignored;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &oldProtect)) return FALSE;
    InterlockedExchangePointer(slot, replacement);
    return VirtualProtect(slot, sizeof(*slot), oldProtect, &ignored);
}

#include "ParamOverride.h"
#include "SaveExtension.h"
#include "RespecRuntime.h"
#include "LowerLevel.h"
#include "RiposteSpells.h"
#include "SellDuplicates.h"
#include "OptimizeArmor.h"
#define BURN_BOSS_SOULS_RUNTIME
#include "BurnBossSouls.h"
#include "QualityInput.h"

// Explicit initialization lets the launcher report a failure before starting the game.
__declspec(dllexport) DWORD WINAPI InitializeQSouls(void *unused)
{
    (void)unused;
    wchar_t root[MAX_PATH];
    DWORD length = GetModuleFileNameW(self, root, MAX_PATH);
    if (!length || length >= MAX_PATH) return ERROR_BUFFER_OVERFLOW;
    wchar_t *slash = wcsrchr(root, L'\\');
    if (!slash) return ERROR_BAD_PATHNAME;
    *slash = 0;
    slash = wcsrchr(root, L'\\');
    if (!slash) return ERROR_BAD_PATHNAME;
    *slash = 0;
    DWORD pathError = initializeTitleMusicPaths(root);
    if (pathError) return pathError;
    DWORD parameterError = initializeParamOverride(root);
    if (parameterError) return parameterError;
    DWORD assetError = loadRespecOverrides(root);
    if (assetError) return assetError;
    DWORD saveError = initializeSaveExtension();
    if (saveError) return saveError;
    initializeControllerHelper(root);
    readStartupAudio();
    cameraGlobal = findCameraGlobal();
    optionsGlobal = findOptionsGlobal();
    titleMenuGlobal = findTitleMenuGlobal((BYTE *)GetModuleHandleW(NULL));
    if (!cameraGlobal || !optionsGlobal || !titleMenuGlobal) return ERROR_REVISION_MISMATCH;
    DWORD overlayError = initializeTitleOverlay(root, titleOverlayVisible, logMessage);
    if (overlayError) return overlayError;
    DWORD qualityError = initializeQualitySettings(root, logMessage);
    if (qualityError) return qualityError;
    DWORD eldenRingError = initializeEldenRingInput((BYTE *)GetModuleHandleW(NULL));
    if (eldenRingError) return eldenRingError;
    DWORD respecError = initializeRespec(gameplayLoaded);
    if (respecError) return respecError;
    DWORD riposteError = initializeRiposteSpells();
    if (riposteError) {
        logMessage("Riposte spell initialization failed.");
        return riposteError;
    }
    DWORD sellError = initializeSellDuplicates();
    if (sellError) {
        logMessage("Sell duplicates initialization failed.");
        return sellError;
    }
    DWORD armorError = initializeOptimizeArmor();
    if (armorError) {
        logMessage("Optimize armor initialization failed.");
        return armorError;
    }
    DWORD burnError = initializeBurnBossSouls();
    if (burnError) {
        logMessage("Burn boss souls initialization failed.");
        return burnError;
    }
    DWORD musicError = installTitleMusicHooks();
    if (musicError) return musicError;
    DWORD fallError = minimizeFallDamage();
    if (fallError) {
        logMessage("Fall damage initialization failed.");
        return fallError;
    }
    DWORD introError = skipIntro();
    if (introError) {
        logMessage("Intro skip initialization failed.");
        return introError;
    }
    logMessage("Startup logos skipped; title prompt awaits player input.");
    logTitleMusicReady();
    return ERROR_SUCCESS;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        self = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}
