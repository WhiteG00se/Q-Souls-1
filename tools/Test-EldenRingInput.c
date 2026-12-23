// Read the installed executable as data only; never launch the game or run its code.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/EldenRingInput.h"
#include "Test-EldenRingPad.h"

static BOOL loaded = TRUE;
BOOL gameplayLoaded(void) { return loaded; }

static uintptr_t menuMask;
static const GameString *resolvedTag;
static uintptr_t menuDouble(void) { return menuMask; }
static void *tagDouble(void *messages, GameString *result, const GameString *tag)
{
    (void)messages;
    resolvedTag = tag;
    return result;
}
static BYTE prompts[0x60]; // starts with the number of prompts
static int countDouble(void *list) { return *(int *)list; }
static int currentPrompt;
static void stepDouble(BYTE *list)
{
    if (list[0x2b] && list[0x50]) currentPrompt = (currentPrompt + 1) % *(int *)list;
    list[0x50] = 0;
}
static BYTE toggleDouble(void *input) { return *(BYTE *)input; }
static const wchar_t *hintText;
static const wchar_t *hintDouble(int id) { return id == 17301 ? hintText : NULL; }
static BYTE *callTarget(const BYTE *site)
{
    int32_t offset;
    memcpy(&offset, site + 1, sizeof(offset));
    return (BYTE *)site + 5 + offset;
}

static int testHooks(BYTE *image)
{
    BYTE *switchSite = image + 0x24f9e5, *promptSite = image + 0x54a6b2;
    SetEnvironmentVariableW(L"QSOULS_ELDEN_RING_INPUTS", L"0");
    PAD_CHECK(!initializeEldenRingInput(image) && !eldenRingEnabled && callTarget(switchSite) == image + 0x1a4ef0);
    XINPUT_STATE state = {.Gamepad.wButtons = A};
    remapEldenRing(0, &state, FALSE);
    PAD_CHECK(state.Gamepad.wButtons == A && !padConnected());

    SetEnvironmentVariableW(L"QSOULS_ELDEN_RING_INPUTS", L"1");
    // An unknown game version leaves every site alone.
    promptSite[1] ^= 1;
    PAD_CHECK(initializeEldenRingInput(image) && !eldenRingEnabled && callTarget(switchSite) == image + 0x1a4ef0);
    promptSite[1] ^= 1;
    PAD_CHECK(!initializeEldenRingInput(image) && eldenRingEnabled);
    for (size_t i = 0; i < ARRAYSIZE(eldenRingCalls); ++i) {
        NativeCalls *call = &eldenRingCalls[i];
        PAD_CHECK(callTarget(call->sites[0]) == call->relay && !memcmp(call->relay + 6, &call->callback, 8));
    }

    PAD_CHECK(placeDouble(image + 0x71ac10, (void *)menuDouble) && placeDouble(image + 0x54a1b0, (void *)tagDouble));
    PAD_CHECK(placeDouble(image + 0x4e7190, (void *)countDouble) && placeDouble(image + 0x1a4ef0, (void *)toggleDouble));
    PAD_CHECK(placeDouble(image + 0x53d100, (void *)hintDouble) && placeDouble(image + 0x4e66c0, (void *)stepDouble));
    *(void **)(image + 0x1c7b658) = NULL;
    BYTE toggled = 0;
    int *promptCount = (int *)prompts;
    PAD_CHECK(eldenRingMode() == PadRaw); // The game has not reported its menus yet.
    PAD_CHECK(!promptSwitched(&toggled) && eldenRingMode() == PadPlay);
    *(BYTE **)(image + 0x1c7b658) = prompts;
    *promptCount = 1;
    PAD_CHECK(!promptSwitched(&toggled) && eldenRingMode() == PadPlay);
    *promptCount = 2;
    PAD_CHECK(!promptSwitched(&toggled) && eldenRingMode() == PadSwitch);
    menuMask = 0x80;
    PAD_CHECK(!promptSwitched(&toggled) && eldenRingMode() == PadPopup);
    menuMask = 0x81;
    PAD_CHECK(!promptSwitched(&toggled) && eldenRingMode() == PadRaw);
    menuMask = *promptCount = 0;
    promptSwitched(&toggled);
    loaded = FALSE;
    PAD_CHECK(eldenRingMode() == PadRaw);
    loaded = TRUE;
    openMenusTime -= PadStaleTime + 100;
    PAD_CHECK(eldenRingMode() == PadRaw);
    promptSwitched(&toggled);

    static BYTE input[0x40];
    *(BYTE **)(image + 0x1cb5490) = input;
    GameString result, action = {.pointer = L"startAction", .length = 11, .capacity = 15};
    GameString other = {.text = L"action", .length = 6, .capacity = 7};
    *(int *)(input + 0x20) = 3;
    hintText = L"<?changeEquStyle?>:Toggle";
    PAD_CHECK(switchHint(17301) == hintText);
    PAD_CHECK(resolvePrompt(NULL, &result, &action) == &result && resolvedTag == &action); // No controller yet
    remapEldenRing(0, &state, FALSE);
    PAD_CHECK(!state.Gamepad.wButtons);
    resolvePrompt(NULL, &result, &action);
    PAD_CHECK(resolvedTag->length == 14 && !wcscmp(resolvedTag->pointer, L"changeEquStyle"));
    PAD_CHECK(!wcscmp(switchHint(17301), L"<?selectLR?>:Toggle") && !switchHint(17300));
    for (*promptCount = 2; *promptCount <= 4; ++*promptCount)
        for (int start = 0; start < *promptCount; ++start)
            for (int back = 0; back < 2; ++back) {
                currentPrompt = start;
                PAD_CHECK(!promptSwitched(&toggled) && currentPrompt == start); // Nothing was pressed.
                remappedPads[0].switched = back ? -1 : 1;
                PAD_CHECK(promptSwitched(&toggled) && !remappedPads[0].switched);
                PAD_CHECK(!prompts[0x2b]);
                prompts[0x2b] = prompts[0x50] = 1; // The game steps once more.
                stepDouble(prompts);
                prompts[0x2b] = 0;
                PAD_CHECK(currentPrompt == (start + (back ? *promptCount - 1 : 1)) % *promptCount);
            }
    resolvePrompt(NULL, &result, &other);
    PAD_CHECK(resolvedTag == &other);
    *(int *)(input + 0x20) = 1;
    resolvePrompt(NULL, &result, &action);
    PAD_CHECK(resolvedTag == &action && switchHint(17301) == hintText); // Keyboard prompts stay unchanged.
    return 0;
}

int wmain(int argc, wchar_t **argv)
{
    PAD_CHECK(argc == 2);
    if (testEldenRingPad()) return 1;
    HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    PAD_CHECK(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    PAD_CHECK(mapping);
    BYTE *view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    PAD_CHECK(view);
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(view + ((IMAGE_DOS_HEADER *)view)->e_lfanew);
    BYTE *image = VirtualAlloc(NULL, nt->OptionalHeader.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    PAD_CHECK(image);
    IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        memcpy(image + section->VirtualAddress, view + section->VirtualAddress, section->Misc.VirtualSize);
    UnmapViewOfFile(view); CloseHandle(mapping); CloseHandle(file);
    if (testHooks(image)) return 1;
    puts("PASS: Elden Ring controller layout, menu detection, prompts and call sites.");
    return 0;
}
