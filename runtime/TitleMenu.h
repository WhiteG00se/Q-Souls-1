#pragma once
#include "IntroSkip.h"

// Follow the "title open" check to its flag getter, then to the menu manager global.
static uintptr_t findTitleMenuGlobal(BYTE *base)
{
    const BYTE check[] = {0x48,0x83,0xec,0x28,0xb9,0x14,0,0,0,0xe8,0,0,0,0,
        0x85,0xc0,0x0f,0x95,0xc0,0x48,0x83,0xc4,0x28,0xc3};
    const char checkMask[] = "xxxxxxxxxx????xxxxxxxxxx";
    const BYTE getter[] = {0x48,0x8b,0x05,0,0,0,0,0x48,0x63,0xd1,0x8b,0x44,0x90,0x30,0xc3};
    const char getterMask[] = "xxx????xxxxxxxx";
    _Static_assert(sizeof(checkMask) == sizeof(check) + 1, "Title check signature mask length");
    _Static_assert(sizeof(getterMask) == sizeof(getter) + 1, "Menu flag getter signature mask length");
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    uintptr_t found = 0;
    for (WORD n = 0; n < nt->FileHeader.NumberOfSections; ++n, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE *data = base + section->VirtualAddress;
        for (size_t i = 0; i + sizeof(check) <= section->Misc.VirtualSize; ++i) {
            if (!introPattern(data + i, check, checkMask, sizeof(check))) continue;
            int32_t relative;
            memcpy(&relative, data + i + 10, sizeof(relative));
            int64_t target = (data + i + 14 - base) + (int64_t)relative;
            if (target < 0 || (uint64_t)target + sizeof(getter) > nt->OptionalHeader.SizeOfImage ||
                !introPattern(base + target, getter, getterMask, sizeof(getter))) continue;
            if (found) return 0; // Refuse ambiguous layouts.
            memcpy(&relative, base + target + 3, sizeof(relative));
            found = (uintptr_t)(base + target + 7) + relative;
        }
    }
    return found;
}
