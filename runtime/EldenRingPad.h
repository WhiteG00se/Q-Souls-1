#pragma once
#include <windows.h>
#include <xinput.h>

// Elden Ring controller layout, applied to XInput before the game reads it.
// Keep this file identical in Q-Souls-1 and Q-Souls-2.
//   Tap Y         interact (the game's A)
//   Hold Y + RB   two-hand the right weapon (the game's short Y press)
//   Hold Y + LB   two-hand the left weapon (the game's long Y press)
//   D-pad left/right  switch between overlapping prompts
typedef enum {
    PadRaw,   // menus, loading and unknown states: leave the controller alone
    PadPopup, // a message over gameplay: A still confirms it
    PadPlay,
    PadSwitch // play with overlapping prompts
} PadMode;

enum { PadShoulders = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER };
enum { PadSides = XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT };
enum { PadTapTime = 80, PadHoldTime = 1000, PadGapTime = 50, PadStaleTime = 250 };

typedef struct { ULONGLONG from, until; } PadPulse;
typedef struct {
    WORD previous, output;
    WORD blocked; // held buttons the game must not see until they are released
    WORD chord;   // shoulders of the latest Y combination
    BOOL interact, choosing;
    int switched; // -1 for the previous prompt, 1 for the next one
    ULONGLONG chordTime;
    DWORD changes;
    PadPulse a, y;
} PadRemap;

static inline BOOL padPulsing(const PadPulse *pulse, ULONGLONG now)
{
    return now >= pulse->from && now < pulse->until;
}
static inline void padPress(PadPulse *pulse, BOOL down, ULONGLONG now, unsigned duration)
{
    // The game needs to see a release before the next press.
    pulse->from = down ? now + PadGapTime : now;
    pulse->until = pulse->from + duration;
}

// pairTime is how long to wait for the second shoulder button of Y + RB + LB.
static inline void remapPad(PadRemap *pad, XINPUT_STATE *state, PadMode mode, ULONGLONG now, unsigned pairTime)
{
    WORD raw = state->Gamepad.wButtons, fresh = raw & ~pad->previous;
    pad->previous = raw;
    pad->blocked &= raw;
    if (mode >= PadPlay) pad->blocked |= raw & XINPUT_GAMEPAD_A;
    if (mode != PadSwitch) pad->switched = 0;
    else if (fresh & PadSides) {
        pad->switched = fresh & XINPUT_GAMEPAD_DPAD_RIGHT ? 1 : -1;
        pad->blocked |= fresh & PadSides;
    }
    if (mode == PadRaw) {
        // Opening a menu cancels every press that is running, queued or still being decided.
        pad->a.until = pad->y.until = 0;
        pad->interact = pad->choosing = FALSE;
    } else {
        pad->blocked |= raw & XINPUT_GAMEPAD_Y;
        if (fresh & XINPUT_GAMEPAD_Y) pad->interact = TRUE;
        WORD shoulders = fresh & PadShoulders;
        // A shoulder button that was already held, such as a guard, stays with the game.
        if (shoulders && (raw & XINPUT_GAMEPAD_Y)) {
            // Let a running Y press finish: cut short, a long one would count as a tap.
            if (!(pad->blocked & PadShoulders) && now >= pad->y.until) {
                pad->choosing = TRUE;
                pad->chordTime = now;
                pad->chord = 0;
            }
            if (pad->choosing) pad->chord |= shoulders;
            pad->blocked |= shoulders;
            pad->interact = FALSE;
        }
    }
    if (pad->choosing && (now - pad->chordTime >= pairTime || pad->chord == PadShoulders || !(raw & XINPUT_GAMEPAD_Y))) {
        pad->choosing = FALSE;
        padPress(&pad->y, pad->output & XINPUT_GAMEPAD_Y, now, pad->chord == XINPUT_GAMEPAD_RIGHT_SHOULDER ? PadTapTime : PadHoldTime);
    }
    if (pad->interact && !(raw & XINPUT_GAMEPAD_Y)) {
        pad->interact = FALSE;
        padPress(&pad->a, pad->output & XINPUT_GAMEPAD_A, now, PadTapTime);
    }
    WORD output = raw & ~pad->blocked;
    if (padPulsing(&pad->a, now)) output |= XINPUT_GAMEPAD_A;
    if (padPulsing(&pad->y, now)) output |= XINPUT_GAMEPAD_Y;
    if (output != pad->output) ++pad->changes;
    pad->output = output;
    state->Gamepad.wButtons = output;
    state->dwPacketNumber += pad->changes;
}

static inline BOOL eldenRingInputs(void)
{
    wchar_t value[4] = {0};
    return GetEnvironmentVariableW(L"QSOULS_ELDEN_RING_INPUTS", value, 4) == 1 && value[0] == L'1';
}

static PadRemap remappedPads[XUSER_MAX_COUNT];
static volatile ULONGLONG padSeen;

// Prompts change only while the game reads a controller that this file remaps.
static inline BOOL padConnected(void) { return padSeen && GetTickCount64() - padSeen < 1000; }

static BOOL switchBack; // the latest switch goes to the previous prompt

// Decides whether the game switches to the next prompt. Its own switch button is Y,
// which must only two-hand here; a keyboard still works.
static inline BOOL switchPrompt(BOOL pressed)
{
    ULONGLONG now = GetTickCount64();
    int switched = 0;
    for (int i = 0; i < XUSER_MAX_COUNT; ++i) {
        PadRemap *pad = &remappedPads[i];
        if (now >= pad->y.from && now < pad->y.until + PadGapTime) pressed = FALSE;
        if (pad->switched) switched = pad->switched;
        pad->switched = 0;
    }
    if (pressed || switched) switchBack = switched < 0;
    return pressed || switched;
}

// A disconnected controller must not finish its combination after reconnecting.
static inline void forgetUser(DWORD user)
{
    if (user < XUSER_MAX_COUNT) remappedPads[user] = (PadRemap){0};
}

static inline void remapUser(DWORD user, XINPUT_STATE *state, PadMode mode, unsigned pairTime)
{
    if (user >= XUSER_MAX_COUNT) return;
    padSeen = GetTickCount64();
    remapPad(&remappedPads[user], state, mode, padSeen, pairTime);
}
