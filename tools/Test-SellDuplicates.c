// Resolves signatures in the installed executable without running game code; the rest uses fixtures.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void logMessage(const char *message) { (void)message; }
#include "../runtime/SellDuplicates.h"
#define CHECK(ok, label) do { if (!(ok)) { fprintf(stderr, "FAIL: %s (line %d)\n", label, __LINE__); return 1; } } while (0)

enum { Goods = 0x40000000, Ring = 0x20000000 };
static _Alignas(8) BYTE owner[0x800], data[0x18], menus[0xde0];
static uintptr_t dataPointer = (uintptr_t)data, menuPointer = (uintptr_t)menus;
static SellEntry first[2], rest[32];
static int worn[4], wornCount, opened;
static void link(BYTE *to, size_t offset, const void *value) { memcpy(to + offset, &value, sizeof(value)); }

// Fixture weapon IDs: 1000000+ shields, 2000000+ arrows, 3000000+ bolts, 9000000+ unknown.
static void fakeParam(SellParam *out, int id)
{
    static BYTE row[0xf0];
    row[0xe2] = id / 1000000 == 1 ? 12 : id / 1000000 == 2 ? 13 : id / 1000000 == 3 ? 14 : 1;
    memset(out, 0xcc, 0x28); // Size the native lookup writes
    out->row = id >= 9000000 ? NULL : row;
}
static int fakePrice(SellEntry *item) { return item->id / 100 == 777 ? 0 : item->id / 100 == 778 ? -1 : 100 + item->id % 100; }
static int fakeEquipped(BYTE *equip, int category, int id, int index)
{
    SellEntry *item = sellEntry(equip, index);
    for (int i = 0; i < wornCount; ++i) if (worn[i] == index && item->category == category && item->id == id) return i;
    return -1;
}
static int fakeRemove(BYTE *equip, int index, int amount, BYTE a, BYTE b, BYTE c)
{
    SellEntry *item = sellEntry(equip, index);
    if (a || b || c != 1 || item->id / 100 == 555) return item->count; // 555: refused by the game.
    item->count += amount;
    if (!item->count) item->valid = 0;
    return item->count;
}
// Two loaded text tables, each starting with the question.
static BYTE messages[0x340];
static uintptr_t messagePointer = (uintptr_t)messages;
static wchar_t patchText[] = L"Souls: +0000000000", baseText[] = L"Souls: +0000000000";
static wchar_t *fakeText(uintptr_t table, int id) { return id == SellConfirmText ? (wchar_t *)table : NULL; }
static void fakeOpen(void) { ++opened; }

static void fill(const SellEntry *items, int count)
{
    memset(first, 0, sizeof(first)); memset(rest, 0, sizeof(rest));
    for (int i = 0; i < count; ++i) (i < 2 ? first : rest)[i] = items[i];
    int size = 2;
    memcpy(owner + 0x280 + 0x130, &count, 4); memcpy(owner + 0x280 + 0x140, &size, 4);
    link(owner, 0x280 + 0x150, first); link(owner, 0x280 + 0x158, rest);
}
static unsigned remaining(int count)
{
    unsigned mask = 0;
    for (int i = 0; i < count; ++i) mask |= (unsigned)(sellEntry(owner + 0x280, i) != NULL) << i;
    return mask;
}
static int souls(int offset) { int value; memcpy(&value, owner + offset, 4); return value; }
static void setSouls(int held, int total) { memcpy(owner + 0x94, &held, 4); memcpy(owner + 0x98, &total, 4); }
static void request(int value) { memcpy(menus + 0xdd8, &value, 4); sellShopOpened(); }

int wmain(int argc, wchar_t **argv)
{
    (void)initializeRespec; (void)initializeSellDuplicates;
    CHECK(argc == 2, "installed EXE path required");
    HMODULE module = LoadLibraryExW(argv[1], NULL, DONT_RESOLVE_DLL_REFERENCES);
    CHECK(module, "map installed executable");
    BYTE *image = (BYTE *)module;
    NativeCalls hook = {0};
    CHECK(!prepareSellDuplicates(image, &hook), "installed sell routines recognized");
    CHECK((BYTE *)sellPrice == image + 0x74e320 && (BYTE *)sellRemove == image + 0x749310 &&
        (BYTE *)sellEquipped == image + 0x7476d0 && (BYTE *)sellWeaponParam == image + 0x532b20 &&
        sellMenuGlobal == (uintptr_t)image + 0x1c88d98 &&
        sellMessagesGlobal == (uintptr_t)image + 0x1c7e3e8 && (BYTE *)sellFindText == image + 0x53df10, "native sale functions");
    BYTE *site = hook.sites[0];
    CHECK(!nativeApplyCalls(&hook) && sellCallTarget(site) == hook.relay, "sell shop command redirected");
    CHECK(!nativeRestoreCalls(&hook) && sellCallTarget(site) == (BYTE *)sellOpenMenu, "original call restored");
    FreeLibrary(module);

    sellWeaponParam = fakeParam; sellPrice = fakePrice; sellEquipped = fakeEquipped; sellRemove = fakeRemove; sellOpenMenu = fakeOpen;
    sellFindText = fakeText; sellMessagesGlobal = (uintptr_t)&messagePointer;
    link(messages, 0x330, patchText); link(messages, 0xf8, baseText);
    respecDataGlobal = (uintptr_t)&dataPointer; sellMenuGlobal = (uintptr_t)&menuPointer;
    link(data, 0x10, owner);
#define ITEM(type, number, amount) {type, number, amount, 0, 1, {0}}
    const SellEntry items[] = {
        ITEM(SellArmor, 10000, 1), ITEM(SellArmor, 10005, 1), ITEM(SellArmor, 11000, 1),   // 0-2: +5 kept, other piece kept
        ITEM(SellWeapon, 200, 1), ITEM(SellWeapon, 203, 1), ITEM(SellWeapon, 201, 1),      // 3-5: best two kept
        ITEM(SellWeapon, 300, 1), ITEM(SellWeapon, 300, 1),                                // 6-7: another infusion, only two
        ITEM(SellWeapon, 1000000, 1), ITEM(SellWeapon, 1000000, 1),                        // 8-9: one shield kept
        ITEM(SellWeapon, 2000000, 99), ITEM(SellWeapon, 2000000, 99), ITEM(SellWeapon, 2000000, 99), // 10-12: ammunition
        ITEM(Goods, 100, 5), ITEM(Goods, 100, 5), ITEM(Ring, 100, 1), ITEM(Ring, 100, 1),  // 13-16: never sold
        ITEM(SellArmor, 77700, 1), ITEM(SellArmor, 77700, 1), ITEM(SellArmor, 77800, 1), ITEM(SellArmor, 77800, 1), // 17-20: worthless
        ITEM(SellArmor, 55500, 1), ITEM(SellArmor, 55500, 1),                              // 21-22: refused
        ITEM(SellWeapon, 3000000, 9), ITEM(SellWeapon, 3000000, 9), ITEM(SellWeapon, 3000000, 9)}; // 23-25
    enum { Count = ARRAYSIZE(items) };
    fill(items, Count); setSouls(50, 70);
    request(-1);
    CHECK(opened == 1 && remaining(Count) == (1u << Count) - 1 && souls(0x94) == 50, "native sell menu untouched");
    request(SellPreviewRequest);
    CHECK(opened == 1 && remaining(Count) == (1u << Count) - 1 && souls(0x94) == 50, "preview sells nothing");
    // Refused items (21-22) can only be noticed while selling.
    CHECK(!wcscmp(patchText, L"Souls: +400") && !wcscmp(baseText, patchText), "previewed souls");
    request(SellRequest);
    CHECK(opened == 1 && remaining(Count) == (((1u << Count) - 1) & ~(1u << 0 | 1u << 3 | 1u << 9)), "only surplus copies sold");
    CHECK(souls(0x94) == 50 + 300 && souls(0x98) == 70 + 300, "held and total souls");
    request(SellRequest);
    CHECK(souls(0x94) == 350, "second sale finds nothing");
    link(messages, 0x330, NULL);
    sellShowPreview(999999999);
    CHECK(!wcscmp(baseText, L"Souls: +999999999") && !wcscmp(patchText, L"Souls: +400"), "longest amount, missing table");
    link(messages, 0x330, patchText);
    request(SellPreviewRequest);
    CHECK(!wcscmp(patchText, L"Souls: +100"), "preview refreshed");

    const SellEntry copies[] = {ITEM(SellWeapon, 200, 1), ITEM(SellWeapon, 200, 1), ITEM(SellWeapon, 205, 1),
        ITEM(SellWeapon, 200, 1), ITEM(SellArmor, 10000, 1), ITEM(SellArmor, 10003, 1), ITEM(SellArmor, 10003, 1)};
    fill(copies, 7); worn[0] = 3; worn[1] = 4; wornCount = 2;
    request(SellRequest);
    CHECK(remaining(7) == (1u << 2 | 1u << 3 | 1u << 4 | 1u << 5), "equipped copies count but are never sold");
    fill(copies, 4); worn[0] = 0; worn[1] = 1; worn[2] = 3; wornCount = 3;
    request(SellRequest);
    CHECK(remaining(4) == 0xf, "all equipped copies and the best spare stay");
    wornCount = 0;
    const SellEntry unknown[] = {ITEM(SellWeapon, 9000000, 1), ITEM(SellWeapon, 9000000, 1), ITEM(SellWeapon, 9000000, 1)};
    fill(unknown, 3); request(SellRequest);
    CHECK(remaining(3) == 7, "unknown weapons ignored");
    fill(copies, 2 + 5); setSouls(999999950, 999999999); request(SellRequest);
    CHECK(souls(0x94) == 999999999 && souls(0x98) == 999999999 && !souls(0x9c), "souls stay capped");
    fill(NULL, 0); setSouls(5, 6); request(SellRequest);
    CHECK(souls(0x94) == 5 && souls(0x98) == 6, "empty inventory");
    link(data, 0x10, NULL); request(SellRequest);
    CHECK(opened == 1, "missing player ignored");
    puts("PASS: sell duplicates signatures, hook, kept copies, equipment, exclusions and souls.");
    return 0;
}
