// Read the installed executable as data only; never launch or load the game.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/TitleMenu.h"
#define CHECK(ok, label) do { if (!(ok)) { fprintf(stderr, "FAIL: %s\n", label); return 1; } } while (0)

int wmain(int argc, wchar_t **argv)
{
    (void)skipIntro;
    CHECK(argc == 2, "installed executable argument");
    HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(file != INVALID_HANDLE_VALUE, "open executable read-only");
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    CHECK(mapping, "map executable without execution");
    BYTE *base = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CHECK(base, "read executable image");
    uintptr_t global = findTitleMenuGlobal(base);
    CHECK(global, "unique title-open check and menu manager");
    // Same manager that the bundled FPS module validates for this executable (bonfire.cpp).
    CHECK(global - (uintptr_t)base == 0x1C88D98, "menu manager address");
    UnmapViewOfFile(base); CloseHandle(mapping); CloseHandle(file);
    puts("PASS: installed title-open check and menu manager.");
    return 0;
}
