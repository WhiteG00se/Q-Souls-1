#pragma once
#include "IntroSkip.h"

// The player's fall damage: none below 5 m, (height / 20)^2 of maximum HP, always lethal from 20 m.
// Treat every harmful height as 5 m, so equipment load and spells still apply. Enemies use another routine.
enum { FallClamp = 9 }; // Offset of the lethal-height check inside the signature.

static BYTE *findFallDamage(BYTE *image, size_t size)
{
    const BYTE code[] = {
        0x0f,0x2f,0x3d,0,0,0,0,0x72,0x56,                       // height < 5 m: no damage
        0x0f,0x2f,0x3d,0,0,0,0,0x72,0x12,                       // height < 20 m: use the formula
        0xf3,0x0f,0x10,0x05,0,0,0,0,0x0f,0x28,0x7c,0x24,0x20,   // otherwise return 100%
        0x48,0x83,0xc4,0x48,0xc3,0x48,0x8b,0xca
    };
    const char mask[] = "xxx????xxxxx????xxxxxx????xxxxxxxxxxxxx";
    _Static_assert(sizeof(mask) == sizeof(code) + 1, "Fall damage signature mask length");
    BYTE *found = NULL;
    for (size_t i = 0; i + sizeof(code) <= size; ++i) {
        if (!introPattern(image + i, code, mask, sizeof(code))) continue;
        if (found) return NULL;
        found = image + i;
    }
    return found;
}

static DWORD patchFallDamage(BYTE *code)
{
    // movss xmm7, [5 m]; jmp formula
    BYTE patch[] = {0xf3,0x0f,0x10,0x3d,0,0,0,0,0xeb,0x11};
    BYTE *site = code + FallClamp;
    int32_t relative;
    memcpy(&relative, code + 3, sizeof(relative));
    relative -= FallClamp + 8 - 7; // Same constant, seen from the later instruction.
    memcpy(patch + 4, &relative, sizeof(relative));
    DWORD previous, ignored;
    if (!VirtualProtect(site, sizeof(patch), PAGE_EXECUTE_READWRITE, &previous)) return GetLastError();
    memcpy(site, patch, sizeof(patch));
    DWORD error = FlushInstructionCache(GetCurrentProcess(), site, sizeof(patch)) ? ERROR_SUCCESS : GetLastError();
    if (!VirtualProtect(site, sizeof(patch), previous, &ignored) && !error) error = GetLastError();
    return error;
}

static DWORD minimizeFallDamage(void)
{
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    BYTE *found = NULL;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE *code = findFallDamage(base + section->VirtualAddress, section->Misc.VirtualSize);
        if (!code) continue;
        if (found) return ERROR_REVISION_MISMATCH;
        found = code;
    }
    return found ? patchFallDamage(found) : ERROR_REVISION_MISMATCH;
}
