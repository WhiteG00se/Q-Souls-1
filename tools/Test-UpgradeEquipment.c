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
static _Alignas(8) BYTE owner[0x800], data[0x18], world[0x70], character[0x960], menus[0xde0];
static uintptr_t dataPointer = (uintptr_t)data, worldPointer = (uintptr_t)world, menuPointer = (uintptr_t)menus;
static SellEntry first[2], rest[32];
static int changeCalls, syncCalls, opened;
static void link(BYTE *to, size_t offset, const void *value) { memcpy(to + offset, &value, sizeof(value)); }

typedef struct { int baseId, mset, maxLv; BYTE wepType; } FakeWeapon;
static const FakeWeapon fakeWeapons[] = {
    {100000, 0, 15, 1},     // Regular Dagger (+15)
    {200000, 0, 15, 1},     // Regular Straight Sword (+15)
    {200200, 200, 5, 1},    // Lightning Straight Sword (+5)
    {200800, 800, 10, 1},   // Fire Straight Sword (+10)
    {300800, 800, 10, 1},   // Fire Greatsword (+10)
    {310000, 1200, 5, 1},   // Twinkling Black Knight Sword (+5)
    {320000, 1200, 5, 1},   // Twinkling Silver Knight Sword (+5)
    {400000, 1100, 5, 1},   // Dragon Scale weapon (+5)
    {410000, 2200, 5, 1},   // Dragon Scale weapon (mset 2200, +5)
    {500000, 1300, 5, 1},   // Demon Titanite weapon (+5)
    {510000, 2500, 5, 1},   // Demon Titanite weapon (mset 2500, +5)
    {600000, 0, 0, 8},      // Catalyst (unupgradeable, originEquipWep[1] == -1)
    {700000, 0, 15, 13},    // Arrow (excluded)
    {800000, 0, 15, 14},    // Bolt (excluded)
    {900000, -1, 5, 12},    // Unupgradeable shield (mset -1)
};

static void fakeWeaponParam(SellParam *out, int id)
{
    static BYTE row[0x110];
    memset(out, 0, sizeof(*out));
    out->id = id;
    int base = id >= 0 ? id - id % 100 : -1;
    out->baseId = base;
    for (size_t i = 0; i < ARRAYSIZE(fakeWeapons); ++i) {
        if (fakeWeapons[i].baseId != base) continue;
        memset(row, 0, sizeof(row));
        memcpy(row + 0x58, &fakeWeapons[i].mset, 4);
        for (int k = 0; k <= 15; ++k) {
            int origin = k <= fakeWeapons[i].maxLv ? base : -1;
            memcpy(row + 0x5c + k * 4, &origin, 4);
        }
        row[0xe2] = fakeWeapons[i].wepType;
        out->row = row;
        return;
    }
}

typedef struct { int baseId, mset; short rtype; } FakeProtector;
static const FakeProtector fakeProtectors[] = {
    {50000, 7000, 0},   // Regular Armor (+10)
    {160000, 7200, 0},  // Regular Armor mset 7200 (+10)
    {10000, 7100, 100}, // Twinkling Armor (+5)
    {550000, -1, 0},    // Havel Armor (unupgradeable)
    {2230000, 0, 7000}, // Unupgradeable dummy armor
};

static void fakeProtectorParam(SellParam *out, int id)
{
    static BYTE row[0xe8];
    memset(out, 0, sizeof(*out));
    out->id = id;
    int base = id >= 0 ? id - id % 100 : -1;
    out->baseId = base;
    for (size_t i = 0; i < ARRAYSIZE(fakeProtectors); ++i) {
        if (fakeProtectors[i].baseId != base) continue;
        memset(row, 0, sizeof(row));
        memcpy(row + 0x30, &fakeProtectors[i].mset, 4);
        memcpy(row + 0xc8, &fakeProtectors[i].rtype, 2);
        out->row = row;
        return;
    }
}

static void fakeChangeId(BYTE *equip, int index, int newId)
{
    SellEntry *entry = sellEntry(equip, index);
    if (!entry) abort();
    entry->id = newId;
    ++changeCalls;
}
static void fakeSyncCharacter(void *target)
{
    if (target != character) abort();
    ++syncCalls;
}

static BYTE messages[0x340];
static uintptr_t messagePointer = (uintptr_t)messages;
static wchar_t patchText[] = L"Items: 0000000000", baseText[] = L"Items: 0000000000";
static wchar_t *fakeText(uintptr_t table, int id) { return id == UpgradeConfirmText ? (wchar_t *)table : NULL; }
static void fakeOpen(void) { ++opened; }

static void fill(const SellEntry *items, int count)
{
    memset(first, 0, sizeof(first)); memset(rest, 0, sizeof(rest));
    for (int i = 0; i < count; ++i) (i < 2 ? first : rest)[i] = items[i];
    int size = 2;
    memcpy(owner + 0x280 + 0x130, &count, 4); memcpy(owner + 0x280 + 0x140, &size, 4);
    link(owner, 0x280 + 0x150, first); link(owner, 0x280 + 0x158, rest);
}
static int entryId(int index) { return sellEntry(owner + 0x280, index)->id; }
static void request(int value) { memcpy(menus + 0xdd8, &value, 4); sellShopOpened(); }

int wmain(int argc, wchar_t **argv)
{
    (void)initializeRespec; (void)initializeSellDuplicates;
    CHECK(argc == 2, "installed EXE path required");
    HMODULE module = LoadLibraryExW(argv[1], NULL, DONT_RESOLVE_DLL_REFERENCES);
    CHECK(module, "map installed executable");
    BYTE *image = (BYTE *)module;
    NativeCalls hook = {0};
    CHECK(!prepareSellDuplicates(image, &hook), "installed sell and upgrade routines recognized");
    CHECK((BYTE *)upgradeProtectorParam == image + 0x52eb90 && (BYTE *)upgradeChangeId == image + 0x749610 &&
        (BYTE *)upgradeSyncCharacter == image + 0x35c990, "native protector lookup, ChangeItemId and peer sync");
    FreeLibrary(module);

    sellWeaponParam = fakeWeaponParam; upgradeProtectorParam = fakeProtectorParam; upgradeChangeId = fakeChangeId;
    upgradeSyncCharacter = fakeSyncCharacter;
    sellOpenMenu = fakeOpen; sellFindText = fakeText; sellMessagesGlobal = (uintptr_t)&messagePointer;
    link(messages, 0x330, patchText); link(messages, 0xf8, baseText);
    respecDataGlobal = (uintptr_t)&dataPointer; respecWorldGlobal = (uintptr_t)&worldPointer; sellMenuGlobal = (uintptr_t)&menuPointer;
    link(data, 0x10, owner); link(world, 0x68, character);

#define ITEM(type, number, amount) {type, number, amount, 0, 1, {0}}
    const SellEntry items[] = {
        ITEM(SellWeapon, 100012, 1), // 0: Regular weapon +12 (highest Regular)
        ITEM(SellWeapon, 200003, 1), // 1: Regular weapon +3 -> +12
        ITEM(SellArmor, 50002, 1),   // 2: Regular armor +2 -> +10 (clamped to armor max!)
        ITEM(SellArmor, 160000, 1),  // 3: Regular armor (mset 7200) +0 -> +10
        ITEM(SellWeapon, 200200, 1), // 4: Lightning +0 (separate pool, stays +0)
        ITEM(SellWeapon, 200804, 1), // 5: Fire +4 (highest Fire)
        ITEM(SellWeapon, 300801, 1), // 6: Fire +1 -> +4
        ITEM(SellWeapon, 310002, 1), // 7: Twinkling weapon +2 (highest Twinkling)
        ITEM(SellWeapon, 320000, 1), // 8: Twinkling weapon +0 -> +2
        ITEM(SellArmor, 10000, 1),   // 9: Twinkling armor +0 -> +2
        ITEM(SellWeapon, 400003, 1), // 10: Dragon +3 (highest Dragon)
        ITEM(SellWeapon, 410000, 1), // 11: Dragon (mset 2200) +0 -> +3
        ITEM(SellWeapon, 500004, 1), // 12: Demon +4 (highest Demon)
        ITEM(SellWeapon, 510001, 1), // 13: Demon (mset 2500) +1 -> +4
        ITEM(SellWeapon, 600000, 1), // 14: Catalyst (unupgradeable)
        ITEM(SellWeapon, 700000, 99),// 15: Arrow (excluded)
        ITEM(SellWeapon, 800000, 99),// 16: Bolt (excluded)
        ITEM(SellWeapon, 900000, 1), // 17: Unupgradeable shield
        ITEM(SellArmor, 550000, 1),  // 18: Havel (unupgradeable)
        ITEM(SellArmor, 2230000, 1), // 19: Dummy armor (unupgradeable)
        ITEM(Goods, 100, 5),         // 20: Goods (excluded)
        ITEM(Ring, 100, 1)           // 21: Ring (excluded)
    };
    fill(items, ARRAYSIZE(items));
    character[0x949] = 0; changeCalls = 0; syncCalls = 0;
    request(UpgradePreviewRequest);
    CHECK(!changeCalls && !syncCalls && !character[0x949] && !opened, "preview upgrades nothing");
    CHECK(!wcscmp(patchText, L"Items: 8") && !wcscmp(baseText, patchText), "preview count written to both tables");

    request(UpgradeRequest);
    CHECK(changeCalls == 8 && syncCalls == 1 && (character[0x949] & 8), "all 8 qualifying items upgraded and stats synced");
    CHECK(entryId(0) == 100012 && entryId(1) == 200012, "regular weapons raised to +12");
    CHECK(entryId(2) == 50010 && entryId(3) == 160010, "regular armor raised and clamped to +10");
    CHECK(entryId(4) == 200200, "lightning stays separate at +0");
    CHECK(entryId(5) == 200804 && entryId(6) == 300804, "fire matches fire");
    CHECK(entryId(7) == 310002 && entryId(8) == 320002 && entryId(9) == 10002, "twinkling weapons and armor share pool");
    CHECK(entryId(10) == 400003 && entryId(11) == 410003, "dragon scale weapons share pool");
    CHECK(entryId(12) == 500004 && entryId(13) == 510004, "demon titanite weapons share pool");
    CHECK(entryId(14) == 600000 && entryId(15) == 700000 && entryId(16) == 800000 &&
        entryId(17) == 900000 && entryId(18) == 550000 && entryId(19) == 2230000, "unupgradeable items untouched");

    // Second pass does nothing and refreshes preview to 0.
    character[0x949] = 0; changeCalls = 0; syncCalls = 0;
    request(UpgradePreviewRequest);
    CHECK(!wcscmp(patchText, L"Items: 0"), "preview updates to 0 after upgrade");
    request(UpgradeRequest);
    CHECK(!changeCalls && !syncCalls && !character[0x949], "second upgrade changes nothing");

    // Armor leading regular pool also raises weapons.
    const SellEntry armorLeads[] = {ITEM(SellArmor, 50006, 1), ITEM(SellWeapon, 200000, 1)};
    fill(armorLeads, 2);
    request(UpgradeRequest);
    CHECK(changeCalls == 1 && entryId(1) == 200006, "regular armor +6 raises regular weapon to +6");

    // Empty inventory and missing player safely ignored.
    fill(NULL, 0); changeCalls = 0;
    request(UpgradeRequest);
    CHECK(!changeCalls, "empty inventory");
    link(data, 0x10, NULL);
    request(UpgradeRequest);
    CHECK(!changeCalls && !opened, "missing player ignored");
    puts("PASS: upgrade equipment signatures, material pools, armor clamp, infusions, exclusions, preview and stat refresh.");
    return 0;
}
