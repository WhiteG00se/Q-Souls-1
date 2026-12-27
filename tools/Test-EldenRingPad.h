#pragma once
// State machine checks for ../runtime/EldenRingPad.h. No controller is read.
// Keep this file identical in Q-Souls-1 and Q-Souls-2.
#include <stdio.h>
#define PAD_CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

enum {
    A = XINPUT_GAMEPAD_A, B = XINPUT_GAMEPAD_B, Y = XINPUT_GAMEPAD_Y,
    LB = XINPUT_GAMEPAD_LEFT_SHOULDER, RB = XINPUT_GAMEPAD_RIGHT_SHOULDER
};

static PadRemap testPad;
static DWORD testPacket;
static WORD seenButtons(PadMode mode, unsigned pairTime, ULONGLONG now, WORD buttons)
{
    XINPUT_STATE state = {.dwPacketNumber = 7, .Gamepad = {.wButtons = buttons, .sThumbLX = 123}};
    remapPad(&testPad, &state, mode, now, pairTime);
    testPacket = state.dwPacketNumber;
    return state.Gamepad.sThumbLX == 123 ? state.Gamepad.wButtons : 0xffff;
}
static void resetPad(void) { testPad = (PadRemap){0}; }

static int testEldenRingPad(void)
{
    // Tap Y: one A press on release. A itself does nothing during play.
    resetPad();
    PAD_CHECK(!seenButtons(PadPlay, 0, 1000, Y) && !seenButtons(PadPlay, 0, 1500, Y) && testPacket == 7);
    PAD_CHECK(seenButtons(PadPlay, 0, 1510, 0) == A && testPacket == 8);
    PAD_CHECK(seenButtons(PadPlay, 0, 1510 + PadTapTime - 1, 0) == A && !seenButtons(PadPlay, 0, 1510 + PadTapTime, 0) && testPacket == 9);
    PAD_CHECK(seenButtons(PadPlay, 0, 2000, A | B) == B && !seenButtons(PadPlay, 0, 2010, A));
    // A second tap during the first press is still a separate press.
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y);
    PAD_CHECK(seenButtons(PadPlay, 0, 1010, 0) == A && seenButtons(PadPlay, 0, 1020, Y) == A);
    PAD_CHECK(!seenButtons(PadPlay, 0, 1030, 0) && seenButtons(PadPlay, 0, 1030 + PadGapTime, 0) == A);

    // The game sees a release even if the first press ended between two polls.
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y);
    seenButtons(PadPlay, 0, 1010, 0);
    PAD_CHECK(seenButtons(PadPlay, 0, 1080, Y) == A && !seenButtons(PadPlay, 0, 1095, 0));
    PAD_CHECK(seenButtons(PadPlay, 0, 1095 + PadGapTime, 0) == A);
    // The same after a long frame.
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y);
    seenButtons(PadPlay, 0, 1010, 0);
    PAD_CHECK(seenButtons(PadPlay, 0, 1080, Y) == A && !seenButtons(PadPlay, 0, 1150, 0));
    PAD_CHECK(seenButtons(PadPlay, 0, 1150 + PadGapTime, 0) == A);
    // A queued press is dropped when a menu opens first.
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y);
    seenButtons(PadPlay, 0, 1010, 0);
    seenButtons(PadPlay, 0, 1020, Y);
    PAD_CHECK(!seenButtons(PadPlay, 0, 1030, 0) && !seenButtons(PadRaw, 0, 1060, 0) && !seenButtons(PadRaw, 0, 1100, 0));

    // Y + RB: short Y press, no attack and no interaction afterwards.
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y);
    PAD_CHECK(seenButtons(PadPlay, 0, 1100, Y | RB) == Y && !seenButtons(PadPlay, 0, 1100 + PadTapTime, Y | RB));
    PAD_CHECK(!seenButtons(PadPlay, 0, 1300, RB) && !seenButtons(PadPlay, 0, 1400, 0));
    PAD_CHECK(seenButtons(PadPlay, 0, 1500, RB) == RB);
    // Y + LB: long Y press, even after both buttons are released.
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y);
    PAD_CHECK(seenButtons(PadPlay, 0, 1100, Y | LB) == Y && seenButtons(PadPlay, 0, 1200, 0) == Y);
    PAD_CHECK(seenButtons(PadPlay, 0, 1100 + PadHoldTime - 1, 0) == Y && !seenButtons(PadPlay, 0, 1100 + PadHoldTime, 0));
    // Another combination does not cut a long Y press short.
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y | LB);
    PAD_CHECK(seenButtons(PadPlay, 0, 1100, 0) == Y && seenButtons(PadPlay, 0, 1200, Y | RB) == Y && testPad.chord == LB);
    PAD_CHECK(seenButtons(PadPlay, 0, 1000 + PadHoldTime - 1, 0) == Y && !seenButtons(PadPlay, 0, 1000 + PadHoldTime, 0));
    PAD_CHECK(!seenButtons(PadPlay, 0, 2100, Y) && seenButtons(PadPlay, 0, 2200, Y | RB) == Y && testPad.chord == RB);
    // A guard that is already up stays up and Y still interacts.
    resetPad();
    PAD_CHECK(seenButtons(PadPlay, 0, 1000, LB) == LB && seenButtons(PadPlay, 0, 1100, LB | Y) == LB);
    PAD_CHECK(seenButtons(PadPlay, 0, 1200, LB) == (LB | A));
    // With the guard up, Y + RB still two-hands.
    resetPad();
    seenButtons(PadPlay, 0, 1000, LB);
    seenButtons(PadPlay, 0, 1100, LB | Y);
    PAD_CHECK(seenButtons(PadPlay, 0, 1200, LB | Y | RB) == (LB | Y) && testPad.chord == RB);

    // A pair time waits for the second shoulder button.
    resetPad();
    seenButtons(PadPlay, 100, 1000, Y);
    PAD_CHECK(!seenButtons(PadPlay, 100, 1100, Y | RB) && !seenButtons(PadPlay, 100, 1199, Y | RB));
    PAD_CHECK(seenButtons(PadPlay, 100, 1200, Y | RB) == Y && testPad.chord == RB);
    PAD_CHECK(!seenButtons(PadPlay, 100, 1200 + PadTapTime, Y | RB));
    resetPad();
    seenButtons(PadPlay, 100, 1000, Y);
    PAD_CHECK(!seenButtons(PadPlay, 100, 1100, Y | RB) && seenButtons(PadPlay, 100, 1150, Y | RB | LB) == Y);
    PAD_CHECK(testPad.chord == PadShoulders && seenButtons(PadPlay, 100, 1150 + PadHoldTime - 1, 0) == Y);
    resetPad();
    seenButtons(PadPlay, 100, 1000, Y);
    seenButtons(PadPlay, 100, 1100, Y | RB);
    PAD_CHECK(seenButtons(PadPlay, 100, 1120, 0) == Y); // Released early

    // Menus see the real controller. Buttons held across a change need a release first.
    resetPad();
    PAD_CHECK(seenButtons(PadRaw, 0, 1000, A | Y | RB) == (A | Y | RB));
    PAD_CHECK(seenButtons(PadPlay, 0, 1010, A | Y | RB) == RB && seenButtons(PadPlay, 0, 1020, 0) == 0);
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y);
    PAD_CHECK(!seenButtons(PadRaw, 0, 1010, Y) && !seenButtons(PadRaw, 0, 1020, 0) && seenButtons(PadRaw, 0, 1030, Y) == Y);
    // Holding Y through a menu does not interact afterwards.
    resetPad();
    seenButtons(PadPlay, 0, 1000, Y);
    seenButtons(PadRaw, 0, 1010, Y);
    PAD_CHECK(!seenButtons(PadPlay, 0, 1020, Y) && !seenButtons(PadPlay, 0, 1030, 0));
    // Neither does a controller that disconnected while Y was held.
    remappedPads[0] = (PadRemap){.previous = Y, .blocked = Y, .interact = TRUE};
    forgetUser(0);
    forgetUser(XUSER_MAX_COUNT);
    PAD_CHECK(!remappedPads[0].interact && !remappedPads[0].blocked);
    // Turned off, the controller stays unchanged and nothing is left over from before.
    XINPUT_STATE untouched = {.dwPacketNumber = 7, .Gamepad.wButtons = A | Y};
    LONG setting = eldenRingInputs;
    eldenRingInputs = FALSE;
    remappedPads[0] = (PadRemap){.blocked = Y, .interact = TRUE};
    remapUser(0, &untouched, PadPlay, 0);
    PAD_CHECK(untouched.Gamepad.wButtons == (A | Y) && untouched.dwPacketNumber == 7);
    PAD_CHECK(!remappedPads[0].blocked && !remappedPads[0].interact && !padConnected());
    eldenRingInputs = setting;
    // D-pad left and right switch overlapping prompts instead of weapons, once per press.
    enum { Left = XINPUT_GAMEPAD_DPAD_LEFT, Right = XINPUT_GAMEPAD_DPAD_RIGHT, Up = XINPUT_GAMEPAD_DPAD_UP };
    resetPad();
    PAD_CHECK(seenButtons(PadPlay, 0, 1000, Right) == Right && !testPad.switched);
    PAD_CHECK(seenButtons(PadSwitch, 0, 1010, Right) == Right && !testPad.switched);
    PAD_CHECK(seenButtons(PadSwitch, 0, 1020, Left | Up | A) == Up && testPad.switched == -1);
    testPad.switched = 0;
    PAD_CHECK(!seenButtons(PadSwitch, 0, 1030, Left) && !testPad.switched && !seenButtons(PadPlay, 0, 1040, Left));
    seenButtons(PadSwitch, 0, 1050, 0);
    seenButtons(PadSwitch, 0, 1060, Right);
    PAD_CHECK(testPad.switched == 1 && !seenButtons(PadPlay, 0, 1070, 0) && !testPad.switched);
    remappedPads[1] = (PadRemap){.switched = -1};
    PAD_CHECK(switchPrompt(FALSE) && switchBack && !switchPrompt(FALSE) && switchBack);
    PAD_CHECK(switchPrompt(TRUE) && !switchBack);
    remappedPads[1].y = (PadPulse){GetTickCount64(), GetTickCount64() + 60000};
    PAD_CHECK(!switchPrompt(TRUE));
    remappedPads[1] = (PadRemap){0};
    // Popups accept both A and Y.
    resetPad();
    PAD_CHECK(seenButtons(PadPopup, 0, 1000, A) == A && !seenButtons(PadPopup, 0, 1010, Y) && seenButtons(PadPopup, 0, 1020, 0) == A);
    return 0;
}

// Replace a function in a private image copy with a test double, so that no game code runs.
static BOOL placeDouble(BYTE *at, void *function)
{
    DWORD previous;
    if (!VirtualProtect(at, 14, PAGE_EXECUTE_READWRITE, &previous)) return FALSE;
    memcpy(at, "\xff\x25\0\0\0\0", 6);
    memcpy(at + 6, &function, sizeof(function));
    return FlushInstructionCache(GetCurrentProcess(), at, 14);
}
