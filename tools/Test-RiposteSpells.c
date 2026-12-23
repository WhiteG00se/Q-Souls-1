// Resolves signatures in the installed executable without running game code; the rest uses fixtures.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void logMessage(const char *message) { (void)message; }
#include "../runtime/RiposteSpells.h"
#define CHECK(ok, label) do { if (!(ok)) { fprintf(stderr, "FAIL: %s (line %d)\n", label, __LINE__); return 1; } } while (0)

static _Alignas(8) BYTE world[0x70], character[0x450], control[0x18], data[0x18], owner[0x420], magic[0x80], row[0x40];
static uintptr_t worldPointer = (uintptr_t)world, dataPointer = (uintptr_t)data;
static int throwResult;
static void link(BYTE *from, size_t offset, const void *to) { memcpy(from + offset, &to, sizeof(to)); }

// Spell IDs double as their number of uses; 99 is unlimited and 98 unknown.
static void fakeParam(SpellParam *out, int id)
{
    static BYTE param[0x20];
    int16_t uses = id == 99 ? -1 : (int16_t)id;
    memcpy(param + 0x18, &uses, 2);
    out->row = id == 98 ? NULL : param;
}
static int fakeThrow(BYTE *attacker, BYTE *victim, int index, BYTE flag)
{
    return attacker && !victim && index == 7 && !flag ? throwResult : -2;
}
static int chargesAfter(BYTE type, int result, BYTE *attacker)
{
    SpellSlot *slots = (SpellSlot *)(magic + 0x18);
    for (int i = 0; i < SpellSlots; ++i) slots[i] = (SpellSlot){-1, 0};
    slots[0] = (SpellSlot){5, 0};
    row[0x38] = type; throwResult = result;
    return riposteThrow(attacker, NULL, 7, 0) == result ? slots[0].charges : -1;
}

int wmain(int argc, wchar_t **argv)
{
    (void)initializeRespec; (void)initializeRiposteSpells;
    CHECK(argc == 2, "installed EXE path required");
    HMODULE module = LoadLibraryExW(argv[1], NULL, DONT_RESOLVE_DLL_REFERENCES);
    CHECK(module, "map installed executable");
    NativeCalls hook = {0};
    CHECK(!prepareRiposteSpells((BYTE *)module, &hook), "installed throw and spell routines recognized");
    BYTE *site = hook.sites[0];
    CHECK(!nativeApplyCalls(&hook), "patch private image");
    int32_t relative; memcpy(&relative, site + 1, 4);
    CHECK(site + 5 + relative == hook.relay, "throw call redirected");
    CHECK(!nativeRestoreCalls(&hook), "original call restored");
    FreeLibrary(module);

    spellParam = fakeParam; originalThrow = fakeThrow;
    SpellSlot slots[SpellSlots] = {
        {39,0}, {6,18}, {4,11}, {7,0}, {7,21}, {8,0}, {8,3}, {8,0}, {99,-1}, {98,-1}, {-1,0}, {1,0}};
    const int expected[SpellSlots] = {12, 18, 12, 6, 21, 9, 3, 0, -1, -1, 0, 3};
    restoreSpells(slots);
    for (int i = 0; i < SpellSlots; ++i) CHECK(slots[i].charges == expected[i], "ten percent rounded down plus one, capped at full");
    SpellSlot pair[SpellSlots] = {{5,12}, {5,0}};
    for (int i = 2; i < SpellSlots; ++i) pair[i].id = -1;
    restoreSpells(pair);
    CHECK(pair[0].charges == 15 && pair[1].charges == 3, "remaining use goes to the next copy");

    pair[0] = (SpellSlot){2,0};
    pair[1] = (SpellSlot){2,0};
    restoreSpells(pair);
    CHECK(pair[0].charges == 3 && !pair[1].charges, "only one bonus use across copies");

    respecWorldGlobal = (uintptr_t)&worldPointer; respecDataGlobal = (uintptr_t)&dataPointer;
    link(world, 0x68, character); link(character, 0x448, control); link(control, 0x10, row);
    link(data, 0x10, owner); link(owner, 0x418, magic);
    CHECK(chargesAfter(8, 7, control) == 3 && chargesAfter(12, 7, control) == 3, "ripostes restore spells");
    for (int type = 0; type < 20; ++type)
        CHECK(type == 8 || type == 12 || !chargesAfter((BYTE)type, 7, control), "other throws ignored");
    CHECK(!chargesAfter(8, -1, control), "failed throw ignored");
    BYTE other[0x18]; memcpy(other, control, sizeof(other));
    CHECK(!chargesAfter(8, 7, other), "other characters ignored");
    link(world, 0x68, NULL);
    CHECK(!chargesAfter(8, 7, control), "missing player ignored");
    puts("PASS: riposte signatures, hook, throw types, spell uses and limits.");
    return 0;
}
