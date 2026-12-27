// Resolves AddItem signature in the installed executable without running game code; tests burn logic with fixtures.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void logMessage(const char *message) { (void)message; }
#define BURN_BOSS_SOULS_RUNTIME
#include "../runtime/BurnBossSouls.h"
#define CHECK(ok, label) do { if (!(ok)) { fprintf(stderr, "FAIL: %s (line %d)\n", label, __LINE__); return 1; } } while (0)

static _Alignas(8) BYTE owner[0x800], data[0x18];
static uintptr_t dataPointer = (uintptr_t)data;
static SellEntry first[2], rest[32];
static void link(BYTE *to, size_t offset, const void *value) { memcpy(to + offset, &value, sizeof(value)); }

static struct { int category, id, count; } granted[16];
static int grantedCount, failAddAt = -1, addCalls;
static BOOL refuseRemove;

static int fakeRemove(BYTE *equip, int index, int amount, BYTE a, BYTE b, BYTE c)
{
    SellEntry *item = sellEntry(equip, index);
    if (!item || a || b || c != 1 || refuseRemove) return item ? item->count : 0;
    item->count += amount;
    if (item->count <= 0) { item->count = 0; item->valid = 0; }
    return item->count;
}

static int fakeAddItem(BYTE *equip, int category, int id, int count, BYTE a, BYTE b, BYTE c, BYTE d)
{
    if (equip != owner + 0x280) return -1;
    // Restore path passes 0 flags; normal reward path passes 1,1,0,1.
    BOOL restoring = !a && !b && !c && !d;
    if (!restoring && (a != 1 || b != 1 || c != 0 || d != 1)) return -1;
    if (!restoring && failAddAt >= 0 && addCalls++ == failAddAt) return -1;
    int slots = *(int *)(equip + 0x130), normalStart = *(int *)(equip + 0x140);
    if (category == BossSoulGoods) {
        for (int i = 0; i < slots; ++i) {
            SellEntry *e = sellEntry(equip, i);
            if (e && e->category == category && e->id == id) {
                e->count += count;
                if (!restoring && grantedCount < 16) {
                    granted[grantedCount].category = category;
                    granted[grantedCount].id = id;
                    granted[grantedCount].count = count;
                    ++grantedCount;
                }
                return i;
            }
        }
    }
    SellEntry *normal = *(SellEntry **)(equip + 0x158);
    for (int i = normalStart; i < slots; ++i) {
        if (normal[i].valid) continue;
        normal[i] = (SellEntry){category, id, count, 0, 1, {0}};
        if (!restoring && grantedCount < 16) {
            granted[grantedCount].category = category;
            granted[grantedCount].id = id;
            granted[grantedCount].count = count;
            ++grantedCount;
        }
        return i;
    }
    return -1;
}

static void fillWithCapacity(const SellEntry *items, int count, int capacity)
{
    memset(first, 0, sizeof(first)); memset(rest, 0, sizeof(rest));
    for (int i = 0; i < count; ++i) (i < 2 ? first : rest)[i] = items[i];
    int size = 2;
    memcpy(owner + 0x280 + 0x130, &capacity, 4); memcpy(owner + 0x280 + 0x140, &size, 4);
    link(owner, 0x280 + 0x150, first); link(owner, 0x280 + 0x158, rest);
}

static void fill(const SellEntry *items, int count) { fillWithCapacity(items, count, ARRAYSIZE(rest)); }

static int souls(int offset) { int value; memcpy(&value, owner + offset, 4); return value; }
static void setSouls(int held, int total) { memcpy(owner + 0x94, &held, 4); memcpy(owner + 0x98, &total, 4); }

int wmain(int argc, wchar_t **argv)
{
    (void)initializeRespec; (void)initializeSellDuplicates; (void)initializeBurnBossSouls;
    CHECK(argc == 2, "installed EXE path required");
    HMODULE module = LoadLibraryExW(argv[1], NULL, DONT_RESOLVE_DLL_REFERENCES);
    CHECK(module, "map installed executable");
    BYTE *image = (BYTE *)module;
    CHECK(!prepareBurnBossSouls(image), "AddItem signature recognized");
    CHECK((BYTE *)bossSoulAddItem == image + 0x7479e0, "AddItem RVA matches EquipGameData::AddItem");
    FreeLibrary(module);

    sellRemove = fakeRemove;
    bossSoulAddItem = fakeAddItem;
    respecDataGlobal = (uintptr_t)&dataPointer;
    link(data, 0x10, owner);

    CHECK(ARRAYSIZE(bossSoulRecipes) == 12, "all 12 DS1 boss souls covered");
    CHECK(bossSoulRecipe(-1) == NULL && bossSoulRecipe(12) == NULL, "out-of-range recipe rejected");

#define ITEM(type, number, amount) {type, number, amount, 0, 1, {0}}
    const SellEntry items[] = {
        ITEM(BossSoulGoods, 701, 2), // Soul of Sif x2
        ITEM(BossSoulGoods, 702, 1), // Soul of Gwyn
        ITEM(BossSoulGoods, 710, 1), // Soul of Artorias
        ITEM(BossSoulGoods, 711, 1), // Soul of Manus
        ITEM(BossSoulGoods, 709, 1), // Guardian Soul
        ITEM(BossSoulGoods, 100, 5), // non-boss item ignored
        ITEM(BossSoulWeapon, 701, 1) // wrong category ignored
    };
    fill(items, ARRAYSIZE(items));
    setSouls(1000, 5000);

    int recipes[16], counts[16];
    int n = listHeldBossSouls(recipes, counts, 16);
    CHECK(n == 5, "all 5 held boss souls listed");
    CHECK(bossSoulRecipe(recipes[0])->goodsId == 701 && counts[0] == 2, "Sif x2 listed");
    CHECK(bossSoulRecipe(recipes[1])->goodsId == 702 && counts[1] == 1, "Gwyn listed");
    CHECK(bossSoulRecipe(recipes[2])->goodsId == 709 && counts[2] == 1, "Guardian Soul listed");
    CHECK(bossSoulRecipe(recipes[3])->goodsId == 710 && counts[3] == 1, "Artorias listed");
    CHECK(bossSoulRecipe(recipes[4])->goodsId == 711 && counts[4] == 1, "Manus listed");

    // Burn Soul of Sif (1 of 2): grants True + Cursed Greatsword + Greatshield + 16,000 souls.
    grantedCount = 0;
    CHECK(burnBossSoul(recipes[0]), "burn Sif succeeds");
    CHECK(grantedCount == 3 && granted[0].id == 307000 && granted[1].id == 311000 && granted[2].id == 1507000, "all 3 Sif weapons granted");
    CHECK(souls(0x94) == 17000 && souls(0x98) == 21000, "Sif souls added");
    n = listHeldBossSouls(recipes, counts, 16);
    CHECK(n == 5 && counts[0] == 1, "one Sif soul remains");

    // Burn Soul of Gwyn: Great Lord Greatsword + Sunlight Spear + 20,000 souls.
    grantedCount = 0;
    CHECK(burnBossSoul(recipes[1]), "burn Gwyn succeeds");
    CHECK(grantedCount == 2 && granted[0].category == BossSoulWeapon && granted[0].id == 314000 &&
          granted[1].category == BossSoulGoods && granted[1].id == 5520, "Gwyn sword and Sunlight Spear granted");
    CHECK(souls(0x94) == 37000 && souls(0x98) == 41000, "Gwyn souls added");

    // Burn Soul of Artorias: Abyss Greatsword + Gold Tracer + Dark Silver Tracer.
    grantedCount = 0;
    CHECK(burnBossSoul(recipes[3]), "burn Artorias succeeds");
    CHECK(grantedCount == 3 && granted[0].id == 9012000 && granted[1].id == 9010000 && granted[2].id == 9011000, "Artorias sword and both Tracers granted");

    // Burn Soul of Manus: Manus Catalyst + Pursuers.
    grantedCount = 0;
    CHECK(burnBossSoul(recipes[4]), "burn Manus succeeds");
    CHECK(grantedCount == 2 && granted[0].category == BossSoulWeapon && granted[0].id == 9017000 &&
          granted[1].category == BossSoulGoods && granted[1].id == 3740, "Manus Catalyst and Pursuers granted");

    // Burn Guardian Soul: 0 items, +12,000 souls (test cap at 999,999,999).
    setSouls(999995000, 999998000);
    grantedCount = 0;
    CHECK(burnBossSoul(recipes[2]), "burn Guardian Soul succeeds");
    CHECK(grantedCount == 0 && souls(0x94) == 999999999 && souls(0x98) == 999999999, "Guardian Soul grants capped souls and no items");

    // Failed removal grants nothing.
    refuseRemove = TRUE; grantedCount = 0; setSouls(10, 20);
    CHECK(!burnBossSoul(recipes[0]) && grantedCount == 0 && souls(0x94) == 10, "failed removal grants nothing");
    refuseRemove = FALSE;

    // Burn missing soul fails.
    CHECK(!burnBossSoul(recipes[4]), "burning already consumed soul fails");

    // Full inventory (only 2 free slots for Sif's 3 weapons) rejects without consuming soul.
    const SellEntry tight[] = {
        ITEM(BossSoulGoods, 701, 1), // Sif (needs 3 slots)
        ITEM(BossSoulGoods, 711, 1), // Manus (needs 2 slots if Pursuers not held)
        ITEM(BossSoulGoods, 3740, 99) // Pursuers already at max cap 99
    };
    fillWithCapacity(tight, ARRAYSIZE(tight), ARRAYSIZE(tight) + 2);
    setSouls(50, 50); grantedCount = 0;
    CHECK(listHeldBossSouls(recipes, counts, 16) == 2, "tight fixture has Sif and Manus");
    CHECK(!burnBossSoul(recipes[0]) && grantedCount == 0 && souls(0x94) == 50, "insufficient free slots preserves Sif soul");
    CHECK(listHeldBossSouls(recipes, counts, 16) == 2 && counts[0] == 1, "Sif soul still present after capacity refusal");
    CHECK(!burnBossSoul(recipes[1]) && grantedCount == 0 && souls(0x94) == 50, "Pursuers at 99 cap preserves Manus soul");
    CHECK(listHeldBossSouls(recipes, counts, 16) == 2 && counts[1] == 1, "Manus soul still present after spell cap refusal");

    // Mid-burn AddItem failure on reward #2 rolls back reward #1 and restores the boss soul.
    const SellEntry rollbackFixture[] = { ITEM(BossSoulGoods, 701, 1) };
    fill(rollbackFixture, ARRAYSIZE(rollbackFixture));
    setSouls(77, 88); grantedCount = 0; addCalls = 0; failAddAt = 1;
    CHECK(listHeldBossSouls(recipes, counts, 16) == 1, "rollback fixture has Sif");
    CHECK(!burnBossSoul(recipes[0]) && souls(0x94) == 77 && souls(0x98) == 88, "mid-burn failure grants no souls");
    CHECK(listHeldBossSouls(recipes, counts, 16) == 1 && counts[0] == 1, "mid-burn failure restores Sif soul");
    for (int i = 2; i < (int)ARRAYSIZE(rest); ++i)
        CHECK(!rest[i].valid || rest[i].id == 701, "mid-burn failure rolls back earlier rewards");
    failAddAt = -1;

    puts("PASS: DS1 Burn Boss Souls signature, 12 recipes, listing, rewards, souls cap, capacity and rollback handling.");
    return 0;
}
