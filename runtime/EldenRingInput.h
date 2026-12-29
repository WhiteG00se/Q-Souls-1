#pragma once
#include <wchar.h>
#include "EldenRingPad.h"
#include "NativeCalls.h"
#include "RuntimeStartup.h"

// Dark Souls Remastered side of the Elden Ring controller layout.
BOOL gameplayLoaded(void);

static BYTE *eldenRingImage;
static volatile uintptr_t openMenus;
static volatile BOOL promptsOverlap;
static volatile ULONGLONG openMenusTime;

static int countPrompts(BYTE *prompts) { return ((int (*)(BYTE *))(eldenRingImage + 0x4e7190))(prompts); }

// The game uses the same mask to block gameplay input under menus.
static void watchMenus(int promptCount)
{
    openMenus = ((uintptr_t (*)(void))(eldenRingImage + 0x71ac10))();
    promptsOverlap = promptCount > 1;
    openMenusTime = GetTickCount64();
}

static PadMode eldenRingMode(void)
{
    enum { MessageMenu = 0x80 };
    if (GetTickCount64() - openMenusTime > PadStaleTime || !gameplayLoaded()) return PadRaw;
    if (openMenus) return openMenus == MessageMenu ? PadPopup : PadRaw;
    return promptsOverlap ? PadSwitch : PadPlay;
}

// How the player holds their weapons. The game's Y press only leads back to one hand from a two-handed one.
enum { GripOne = 1, GripLeft = 2, GripRight = 3 };
static volatile LONG currentGrip, wantedGrip;

// Called once per frame during play.
static void changeGrip(void)
{
    enum { OneHandOnly = 42 }; // weapon type
    BYTE *world = *(BYTE **)(eldenRingImage + 0x1c77e50), *player = world ? *(BYTE **)(world + 0x68) : NULL;
    const int *weapons = player ? *(const int **)(player + 0x198) : NULL; // the grip and the types of the left and right weapon
    BYTE *control = player ? *(BYTE **)(player + 0x68) : NULL;
    currentGrip = weapons && control ? weapons[0] : 0;
    int wanted = InterlockedExchange(&wantedGrip, 0);
    if (!wanted || currentGrip < GripLeft) return;
    if (wanted == currentGrip || weapons[wanted - 1] == OneHandOnly) wanted = GripOne;
    BYTE *input = ((BYTE *(*)(BYTE *))(eldenRingImage + 0x321b20))(player);
    if (input) ((BYTE (*)(BYTE *, BYTE *, int))(eldenRingImage + 0x3912a0))(input, control, wanted);
}

// The player's state script asks for the wanted and then for the current grip, and only
// two-hands from one hand. Report one hand to it for a direct switch between the weapons.
static void *(*answerQuery)(void *, int *, void **);
static void *gripQuery(void *script, int *answer, void **query)
{
    enum { WantedGrip = 104, CurrentGrip = 207, WeaponType = 225, CanAct = 300 };
    static void *asking;
    static int wanted;
    int id = ((int (*)(void **))((void **)*query)[1])(query);
    void *result = answerQuery(script, answer, query);
    if (id == WantedGrip) {
        asking = eldenRingInputs ? script : NULL;
        wanted = *answer;
    } else if (id != CurrentGrip && id != WeaponType && id != CanAct) asking = NULL;
    else if (id == CurrentGrip && asking == script && wanted >= GripLeft && *answer >= GripLeft && wanted != *answer) *answer = GripOne;
    return result;
}

static void remapEldenRing(DWORD user, XINPUT_STATE *state, BOOL captured)
{
    PadRemap *pad = &remappedPads[user < XUSER_MAX_COUNT ? user : 0];
    ULONGLONG previous = pad->y.from;
    remapUser(user, state, captured ? PadRaw : eldenRingMode());
    if (user >= XUSER_MAX_COUNT || !eldenRingInputs || pad->y.from == previous || currentGrip < GripLeft) return;
    // Replace the new Y press.
    wantedGrip = pad->chord & XINPUT_GAMEPAD_LEFT_SHOULDER ? GripLeft : GripRight;
    pad->y = (PadPulse){0};
    pad->output &= ~XINPUT_GAMEPAD_Y;
    state->Gamepad.wButtons &= ~XINPUT_GAMEPAD_Y;
}

// The game's "switch prompt" button check, which runs every frame during play.
// Its result moves one prompt forward, so going back first steps the rest of a full round.
static BYTE promptSwitched(void *input)
{
    enum { CanStep = 0x2b, Requested = 0x50 };
    BYTE *prompts = *(BYTE **)(eldenRingImage + 0x1c7b658);
    int count = prompts ? countPrompts(prompts) : 0;
    watchMenus(count);
    changeGrip();
    if (!switchPrompt(((BYTE (*)(void *))(eldenRingImage + 0x1a4ef0))(input))) return FALSE;
    if (!switchBack || count <= 2) return TRUE;
    BYTE canStep = prompts[CanStep];
    for (int steps = count - 2; steps; --steps) {
        prompts[CanStep] = prompts[Requested] = 1;
        ((void (*)(BYTE *))(eldenRingImage + 0x4e66c0))(prompts);
    }
    prompts[CanStep] = canStep;
    return TRUE;
}

// Values 1 and 2 are the keyboard; higher ones are controller icon sets.
static BOOL controllerPrompts(void)
{
    BYTE *input = *(BYTE **)(eldenRingImage + 0x1cb5490);
    return input && *(int *)(input + 0x20) > 2 && padConnected();
}

// The switch hint reads "<?changeEquStyle?>:Toggle". Show the D-pad instead of that button.
static const wchar_t *switchHint(int id)
{
    static const wchar_t button[] = L"<?changeEquStyle?>", dpad[] = L"<?selectLR?>";
    static wchar_t hint[64];
    const size_t skip = ARRAYSIZE(button) - 1, start = ARRAYSIZE(dpad) - 1;
    const wchar_t *text = ((const wchar_t *(*)(int))(eldenRingImage + 0x53d100))(id);
    if (!controllerPrompts() || !text || wcsncmp(text, button, skip) || wcslen(text) >= ARRAYSIZE(hint)) return text;
    wcscpy(hint, dpad);
    wcscpy(hint + start, text + skip);
    return hint;
}

// The game's std::wstring.
typedef struct {
    union { wchar_t text[8]; const wchar_t *pointer; };
    size_t length, capacity;
} GameString;

// Prompts read "<?startAction?>:Open". Resolve that tag to the two-handing button's icon.
static const GameString *promptTag(const GameString *tag)
{
    static const GameString twoHand = {.pointer = L"changeEquStyle", .length = 14, .capacity = 14};
    const wchar_t *name = tag->capacity < 8 ? tag->text : tag->pointer;
    return tag->length == 11 && !wmemcmp(name, L"startAction", 11) ? &twoHand : tag;
}
static void *resolvePrompt(void *messages, GameString *result, const GameString *tag)
{
    if (controllerPrompts()) tag = promptTag(tag);
    return ((void *(*)(void *, GameString *, const GameString *))(eldenRingImage + 0x54a1b0))(messages, result, tag);
}

// The game's controller code and prompt update (0x4e6b40) are tamper-protected. Never patch those.
static NativeCalls eldenRingCalls[3];
static DWORD initializeEldenRingInput(BYTE *image)
{
    static const struct { DWORD site, target; void *callback; } calls[] = {
        {0x24f9e5, 0x1a4ef0, promptSwitched}, {0x54a6b2, 0x54a1b0, resolvePrompt},
        {0x6805c4, 0x53d100, switchHint}
    };
    void **queries = (void **)(image + 0x132e330);
    if (*queries != image + 0x38b540 || memcmp(image + 0x3912a0, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x41\x8b\xd8", 13) ||
        memcmp(image + 0x321b20, "\x48\x8b\x41\x68\x48\x8b\x88\x98\x02", 9) ||
        memcmp(image + 0x38bd45, "\x49\x8b\x87\x98\x01\x00\x00\x8b\x08", 9)) return ERROR_REVISION_MISMATCH;
    eldenRingImage = image;
    DWORD error = ERROR_SUCCESS;
    for (size_t i = 0; !error && i < ARRAYSIZE(calls); ++i) {
        eldenRingCalls[i] = (NativeCalls){.target = image + calls[i].target, .sites = {image + calls[i].site}, .callback = calls[i].callback, .count = 1};
        error = nativePrepareSites(&eldenRingCalls[i]);
    }
    for (size_t i = 0; !error && i < ARRAYSIZE(calls); ++i) error = nativeApplyCalls(&eldenRingCalls[i]);
    if (!error) {
        answerQuery = (void *)*queries;
        if (!replaceImport(queries, (void *)gripQuery)) error = ERROR_WRITE_FAULT;
    }
    if (error) {
        for (size_t i = 0; i < ARRAYSIZE(calls); ++i) nativeRestoreCalls(&eldenRingCalls[i]);
    }
    return error;
}
