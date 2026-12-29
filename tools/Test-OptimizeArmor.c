// Read the installed EXE as data; never execute game code.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../runtime/RuntimeStartup.h"
static void logMessage(const char *m) { (void)m; }
BOOL replaceImport(void **slot, void *replacement) { *slot = replacement; return TRUE; }
#include "../runtime/ArmorOptimizer.h"
volatile LONG armorTargetPercent = 50;
volatile LONG armorStatTenths[ArmorStatCount] = ARMOR_DEFAULT_TENTHS;
#include "../runtime/OptimizeArmor.h"
#define CHECK(x, m) do { if (!(x)) { fprintf(stderr, "FAIL: %s (line %d)\n", m, __LINE__); return 1; } } while (0)

static int equippedSlots[4] = {-1, -1, -1, -1};
static int mockEquippedIds[4] = {900000, 901000, 902000, 903000};
static int mockSound = -1;
static int mockRefreshCount = 0;
static float mockWeight = 10.0f;
static BYTE mockRows[6][232];
static float mockUpg[11] = {1.5f, 1.5f, 1.5f, 1.5f, 1, 1, 1, 1.2f, 1.2f, 1.2f, 1.2f};

static int mockGetEquipped(BYTE *equip, int slot) { (void)equip; return mockEquippedIds[slot - 8]; }
static int mockNakedId(int slot) { return 900000 + slot * 1000; }
static float mockEquipWeight(BYTE *equip, BYTE flag) { (void)equip; (void)flag; return mockWeight; }
static void mockProtParam(SellParam *out, int id)
{
    if (id == 570000 || id == 330000) { out->row = mockRows[5]; out->upgradeRow = NULL; return; }
    int idx = id == 590005 ? 1 : (id / 1000) - 10;
    if (idx < 0 || idx >= 5) { out->row = NULL; out->upgradeRow = NULL; return; }
    out->row = mockRows[idx];
    out->upgradeRow = (id % 100) ? (BYTE *)mockUpg : NULL;
}
static void mockEquipItem(BYTE *dlg, int slot, int invIndex) { (void)dlg; equippedSlots[slot - 8] = invIndex; }
static void mockSoundFn(int id) { mockSound = id; }
static BYTE *mockGetRoot(BYTE *dlg) { return dlg; }
static BYTE *mockFindDialog(BYTE *root, const wchar_t *name) { (void)name; return root; }
static void mockSendMsg(BYTE *widget, int msg, int *payload) { (void)widget; if (msg == ArmorRefreshMessage && payload[2] == 2) ++mockRefreshCount; }
static BYTE mockMenuBtn(BYTE *dlg, int id) { (void)dlg; return id == ArmorSelectButton ? 1 : 0; }
static BYTE mockOrigInput(BYTE *dlg) { (void)dlg; return 42; }

static void fillProtRow(BYTE *row, BYTE slot, float weight, uint16_t phys, uint16_t poise, uint16_t fire, uint16_t durMax)
{
    memset(row, 0, 232);
    *(float *)(row + 0x20) = weight;
    *(uint16_t *)(row + 0xac) = durMax;
    *(uint16_t *)(row + 0xae) = poise;
    *(uint16_t *)(row + 0xb2) = phys;
    *(uint16_t *)(row + 0xb6) = fire;
    row[0xd2] = slot;
}

int wmain(int argc, wchar_t **argv)
{
    (void)initializeRespec; (void)initializeSellDuplicates; (void)initializeOptimizeArmor;
    CHECK(argc == 2, "EXE path required");
    HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(file != INVALID_HANDLE_VALUE, "open game EXE");
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    CHECK(mapping, "map game EXE");
    BYTE *image = (BYTE *)MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CHECK(image, "view game EXE");
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(image + ((IMAGE_DOS_HEADER *)image)->e_lfanew);
    CHECK(armorLayoutValid(image, nt->OptionalHeader.ImageBase), "DS1 Optimize Armor signatures match");
    CHECK(!armorLayoutValid(image, nt->OptionalHeader.ImageBase + 1), "wrong base rejected");
    UnmapViewOfFile(image); CloseHandle(mapping); CloseHandle(file);

    // Pure solver tests: exact global optimum, non-empty slot preserved, never exceed target %, tie-break lighter.
    CHECK(parseArmorTenths(L"0.5", 99) == 5 && parseArmorTenths(L"3.1", 99) == 31 && parseArmorTenths(L"2", 99) == 20, "parse decimal multipliers");
    CHECK(parseArmorTenths(L"-1.0", 7) == 7 && parseArmorTenths(L"abc", 7) == 7 && parseArmorTenths(L"100.0", 7) == 7, "reject invalid multipliers");

    ArmorCandidate head[] = {{5.0f, 30.0, 1}, {10.0f, 55.0, 2}};
    ArmorCandidate body[] = {{10.0f, 60.0, 3}, {15.0f, 80.0, 4}};
    ArmorCandidate arms[] = {{4.0f, 20.0, 5}, {8.0f, 45.0, 6}};
    ArmorCandidate legs[] = {{6.0f, 25.0, 7}, {12.0f, 50.0, 8}};
    const ArmorCandidate *slots[4] = {head, body, arms, legs};
    int counts[4] = {2, 2, 2, 2}, chosen[4];
    // Budget = 100 * 0.70 - 40 = 30.0. Best exact combo: head(10,55)+body(10,60)+arms(8,45)+empty(0,0) = weight 28.0, score 160
    // (beats weight 29.0 and 30.0 combos that also score 160).
    CHECK(solveArmorSlots(slots, counts, 40.0f, 100.0f, 70, chosen), "solver finds optimal combo");
    CHECK(chosen[0] == 2 && chosen[1] == 3 && chosen[2] == 6 && chosen[3] == -1, "exact global optimum with lighter tie-break");
    legs[0].score = 30.0; // Now head(5,30)+body(10,60)+arms(8,45)+legs(6,30) = weight 29.0, score 165 beats 160.
    CHECK(solveArmorSlots(slots, counts, 40.0f, 100.0f, 70, chosen), "solver fills all 4 slots when strictly better");
    CHECK(chosen[0] == 1 && chosen[1] == 3 && chosen[2] == 6 && chosen[3] == 7, "all 4 slots optimal");
    legs[0].score = 25.0;

    // Non-empty chest slot (counts[1] == 0) is left untouched.
    int partialCounts[4] = {2, 0, 2, 2};
    CHECK(solveArmorSlots(slots, partialCounts, 50.0f, 100.0f, 70, chosen), "partial empty slots");
    CHECK(chosen[1] == -1 && chosen[0] == 2 && chosen[2] == 6 && chosen[3] == -1, "non-empty slot untouched and weight cap respected");

    // Already over target weight -> returns FALSE.
    CHECK(!solveArmorSlots(slots, counts, 71.0f, 100.0f, 70, chosen), "over weight budget makes no changes");

    // A load-raising piece makes room for a piece that is too heavy on its own, but never beyond the target.
    ArmorCandidate mask = {4.0f, 10.0, 1}, heavy = {6.0f, 50.0, 2};
    addArmorBonus(&mask, 10.0, 50, 0.0); // 4 weight - 50% of 10 = -1
    const ArmorCandidate *loadSlots[4] = {&mask, NULL, &heavy, NULL};
    int loadCounts[4] = {1, 0, 1, 0};
    CHECK(solveArmorSlots(loadSlots, loadCounts, 44.9f, 100.0f, 50, chosen) && chosen[0] == 1 && chosen[2] == 2, "raised load makes room");
    CHECK(solveArmorSlots(loadSlots, loadCounts, 45.0f, 100.0f, 50, chosen) && chosen[0] == 1 && chosen[2] == -1, "raised load stays safely within target");
    CHECK(solveArmorSlots(loadSlots, loadCounts, 50.5f, 100.0f, 50, chosen) && chosen[0] == 1 && chosen[2] == -1, "raised load brings an overweight character back to the target");
    {
        BYTE row[232] = {0};
        const LONG status[ArmorStatCount] = {0, 0, 0, 0, 0, 0, 0, 10};
        *(uint16_t *)(row + 0xc4) = 10; *(uint16_t *)(row + 0xc0) = 20; *(uint16_t *)(row + 0xc6) = 60;
        CHECK(fabs(ds1ArmorScore(row, NULL, status) - 30.0) < 1e-4, "status resistances count as their average");
    }
    ArmorCandidate father = {1.0f, 20.0, 0}, mother = father, child = father, plain = father;
    addDs1ArmorEffect(&father, 590005, 100.0f, 50); addDs1ArmorEffect(&mother, 600000, 100.0f, 50);
    addDs1ArmorEffect(&child, 610000, 100.0f, 50); addDs1ArmorEffect(&plain, 10000, 100.0f, 50);
    CHECK(fabs(father.weight + 1.5) < 1e-3 && father.score == 20.0 && mother.weight == 1.0f && mother.score == 150.0 &&
          child.score == 85.0 && plain.weight == 1.0f && plain.score == 20.0, "Mask of the Father, Mother and Child effects");

    // End-to-end mock of optimizeEquippedArmor: skips broken armor, Symbol of Avarice, and filled slots.
    BYTE dataRoot[0x20] = {0}, owner[0x600] = {0};
    BYTE *dataRootPtr = dataRoot;
    *(BYTE **)(dataRoot + 0x10) = owner;
    *(float *)(owner + 0x594) = 70.0f; // maxLoad = 70 -> 50% = 35, currentWeight = 10 -> budget = 25.
    SellEntry entries[7] = {0};
    // Winning stats for excluded helms so removing the exclusion would make them win.
    fillProtRow(mockRows[5], 0, 1.0f, 500, 100, 100, 200);
    // 0: Symbol of Avarice (head, id=570000) -> must be skipped
    entries[0].category = SellArmor; entries[0].id = 570000; entries[0].valid = 1; *(int *)((BYTE *)&entries[0] + 0x14) = 100;
    // 1: Broken helmet (id=10000) -> durability 0 -> must be skipped
    entries[1].category = SellArmor; entries[1].id = 10000; entries[1].valid = 1; *(int *)((BYTE *)&entries[1] + 0x14) = 0;
    fillProtRow(mockRows[0], 0, 3.0f, 90, 30, 50, 200);
    // 2: Intact upgraded Mask of the Father (id=590005) -> slot 0, weight 4.0
    entries[2].category = SellArmor; entries[2].id = 590005; entries[2].valid = 1; *(int *)((BYTE *)&entries[2] + 0x14) = 150;
    fillProtRow(mockRows[1], 0, 4.0f, 20, 8, 10, 200);
    // 3: Heavy chest (id=12000) -> slot 1, weight 15.0 (already equipped slot 1 -> must NOT be equipped!)
    entries[3].category = SellArmor; entries[3].id = 12000; entries[3].valid = 1; *(int *)((BYTE *)&entries[3] + 0x14) = 200;
    fillProtRow(mockRows[2], 1, 15.0f, 80, 40, 40, 200);
    // 4: Gauntlets (id=13000) -> slot 2, weight 8.0
    entries[4].category = SellArmor; entries[4].id = 13000; entries[4].valid = 1; *(int *)((BYTE *)&entries[4] + 0x14) = 100;
    fillProtRow(mockRows[3], 2, 8.0f, 30, 10, 20, 200);
    // 5: Heavy leggings (id=14000) -> slot 3, weight 14.5: 4+8+14.5=26.5 only fits with the mask (25 + 50% of 3.5)
    entries[5].category = SellArmor; entries[5].id = 14000; entries[5].valid = 1; *(int *)((BYTE *)&entries[5] + 0x14) = 100;
    fillProtRow(mockRows[4], 3, 14.5f, 15, 2, 5, 200);
    // 6: Crown of Dusk (head, id=330000) -> must be skipped
    entries[6].category = SellArmor; entries[6].id = 330000; entries[6].valid = 1; *(int *)((BYTE *)&entries[6] + 0x14) = 100;

    BYTE *equip = owner + 0x280;
    *(int *)(equip + 0x130) = 7;
    *(int *)(equip + 0x140) = 7;
    *(SellEntry **)(equip + 0x150) = entries;
    mockEquippedIds[1] = 441000; // Chest is already equipped!

    respecDataGlobal = (uintptr_t)&dataRootPtr;
    armorGetEquipped = mockGetEquipped;
    armorNakedId = mockNakedId;
    armorEquipWeight = mockEquipWeight;
    armorProtectorParam = mockProtParam;
    armorEquipItem = mockEquipItem;
    armorFindDialog = mockFindDialog;
    armorMenuButton = mockMenuBtn;
    armorOriginalEquipInput = mockOrigInput;
    respecSound = mockSoundFn;

    static void *dlgVtable[0x100 / 8] = {0};
    dlgVtable[0x78 / 8] = (void *)mockGetRoot;
    dlgVtable[0xd8 / 8] = (void *)mockSendMsg;
    BYTE dlg[0x240] = {0};
    *(void **)dlg = dlgVtable;
    armorImageBase = dlg; // dummy base for widgetNames offsets (ignored by mockFindDialog)

    CHECK(onEquipInput(dlg) == 1, "SELECT triggers optimizer");
    CHECK(equippedSlots[0] == 2 && equippedSlots[1] == -1 && equippedSlots[2] == 4 && equippedSlots[3] == 5,
          "equips best intact non-cursed armor into empty slots only");
    CHECK(mockRefreshCount == 3 && mockSound == 0, "refreshes all 3 equipment UI widgets and plays confirm sound");

    dlg[0x230] = 1;
    CHECK(onEquipInput(dlg) == 42, "busy equipment dialog forwards to native handler");

    puts("PASS: DS1 Optimize Armor signatures, meet-in-the-middle solver, broken/cursed exclusions, empty-slot preservation, and UI refresh.");
    return 0;
}
