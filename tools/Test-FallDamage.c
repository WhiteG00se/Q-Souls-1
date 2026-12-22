// Read the installed executable as data only; never launch or load the game.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/FallDamage.h"
#define CHECK(ok, label) do { if (!(ok)) { fprintf(stderr, "FAIL: %s\n", label); return 1; } } while (0)

static BYTE *operand(BYTE *displacement)
{
    int32_t relative;
    memcpy(&relative, displacement, sizeof(relative));
    return displacement + 4 + relative;
}

int wmain(int argc, wchar_t **argv)
{
    (void)skipIntro; (void)minimizeFallDamage;
    CHECK(argc == 2, "installed executable argument");
    HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(file != INVALID_HANDLE_VALUE, "open executable read-only");
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    CHECK(mapping, "map executable without execution");
    BYTE *base = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CHECK(base, "read executable image");
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    BYTE *found = NULL;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        BYTE *code = findFallDamage(base + section->VirtualAddress, section->Misc.VirtualSize);
        if (!code) continue;
        CHECK(!found, "unique fall damage routine across executable sections");
        found = code;
    }
    CHECK(found, "installed fall damage routine recognized");
    float minimum, lethal;
    memcpy(&minimum, operand(found + 3), sizeof(minimum));
    memcpy(&lethal, operand(found + FallClamp + 3), sizeof(lethal));
    CHECK(minimum == 5 && lethal == 20, "harmful and lethal heights");

    enum { size = 0x200, at = 0x80 };
    BYTE *fixture = VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    CHECK(fixture, "isolated fixture allocation");
    BYTE *code = fixture + at, before[size];
    memcpy(code, found, 0x60);
    CHECK(findFallDamage(fixture, size) == code, "relocated signature recognized");
    CHECK(!findFallDamage(fixture, at + 20), "truncated signature rejected");
    memcpy(fixture + 0x120, found, 0x60);
    CHECK(!findFallDamage(fixture, size), "ambiguous signatures rejected");
    memset(fixture + 0x120, 0, 0x60);
    memcpy(before, fixture, size);
    DWORD previous;
    CHECK(VirtualProtect(fixture, size, PAGE_READONLY, &previous), "read-only fixture");
    CHECK(patchFallDamage(code) == ERROR_SUCCESS, "isolated patch installation");
    BYTE *site = code + FallClamp, *old = before + at + FallClamp;
    CHECK(!memcmp(site, "\xf3\x0f\x10\x3d", 4) && operand(site + 4) == operand(code + 3), "height set to the harmful minimum");
    CHECK(site[8] == 0xeb && 10 + site[9] == 9 + old[8], "formula always used");
    CHECK(!memcmp(fixture, before, at + FallClamp) &&
          !memcmp(site + 10, old + 10, size - at - FallClamp - 10), "surrounding code preserved");
    CHECK(!findFallDamage(fixture, size), "patched routine is not matched again");
    MEMORY_BASIC_INFORMATION info;
    CHECK(VirtualQuery(fixture, &info, sizeof(info)) && info.Protect == PAGE_READONLY, "page protection restored");
    VirtualFree(fixture, 0, MEM_RELEASE);
    UnmapViewOfFile(base); CloseHandle(mapping); CloseHandle(file);
    puts("PASS: installed fall damage signature, heights, ambiguity, clamp, protection.");
    return 0;
}
