#pragma once
// Makes elemental/special weapon path ascensions (Crystal, Lightning, Raw, Magic,
// Enchanted, Divine, Occult, Fire, Chaos) cost 0 souls and keep their upgrade
// material. The player must still hold the required material. Normal upgrades
// (+1..+15, +5->+6, +10->+11), infused upgrades (+1..+10), boss weapon forging
// (materialSetId 1300..2500), unique/dragon upgrades and armor stay untouched.
struct WeaponParamLookupResult {
    int id, pad;
    const BYTE *row;
    int baseId, pad2;
    int reinforceId, pad3;
    const BYTE *reinforceRow;
};
static_assert(offsetof(WeaponParamLookupResult, row) == 0x08 &&
              sizeof(WeaponParamLookupResult) == 0x28, "DSR weapon param lookup");

using WeaponParamLookup = void (*)(void *, int);
WeaponParamLookup lookupWeaponParam;
NativeCalls ascensionSoulCalls{}, ascensionMaterialCalls{};

bool isInfusionMaterialSet(int id)
{
    return id >= 100 && id <= 900 && id % 100 == 0;
}

int ascensionSoulCost(void *menu, const DWORD *handle)
{
    if (handle && (*handle & 0xf0000000u) == 0) {
        int weaponId = (int)(*handle & 0x0fffffffu);
        if (weaponId != 0x0fffffff && weaponId % 100 == 0) {
            WeaponParamLookupResult lookup{};
            lookup.id = lookup.baseId = lookup.reinforceId = -1;
            lookupWeaponParam(&lookup, weaponId);
            if (lookup.row) {
                int materialSetId = 0;
                memcpy(&materialSetId, lookup.row + 0x58, sizeof(materialSetId));
                if (isInfusionMaterialSet(materialSetId)) return 0;
            }
        }
    }
    using Cost = int (*)(void *, const DWORD *);
    return ((Cost)ascensionSoulCalls.target)(menu, handle);
}

void consumeAscensionMaterial(void *out, int materialSetId)
{
    if (isInfusionMaterialSet(materialSetId)) return;
    using OpenMaterial = void (*)(void *, int);
    ((OpenMaterial)ascensionMaterialCalls.target)(out, materialSetId);
}

DWORD installAscension(BYTE *image)
{
    if (memcmp(image + 0x6dc9e5, "\xe8\x36\x61\xe5\xff", 5) ||
        memcmp(image + 0x532bdc, "\x89\x2e\x48\x89\x5e\x08\x89\x7e\x10", 9) ||
        memcmp(image + 0x6dcd9e, "\x03\x59\x58", 3) ||
        memcmp(image + 0x6dc671, "\x48\xc7\x44\x24\x38\x00\x00\x00\x00", 9) ||
        memcmp(image + 0x6dc690, "\x48\x83\x7c\x24\x38\x00\x0f\x84\x14\x01\x00\x00", 12))
        return ERROR_REVISION_MISMATCH;
    lookupWeaponParam = (WeaponParamLookup)(image + 0x532b20);
    ascensionSoulCalls = {};
    ascensionSoulCalls.target = image + 0x6dc980;
    ascensionSoulCalls.callback = (void *)ascensionSoulCost;
    DWORD error = nativePrepareCalls(image, &ascensionSoulCalls, 4);
    if (error) return error;
    ascensionMaterialCalls = {};
    ascensionMaterialCalls.target = image + 0x52df40;
    ascensionMaterialCalls.callback = (void *)consumeAscensionMaterial;
    ascensionMaterialCalls.sites[0] = image + 0x6dc67a;
    ascensionMaterialCalls.count = 1;
    error = nativePrepareSites(&ascensionMaterialCalls);
    if (error) { nativeRestoreCalls(&ascensionSoulCalls); return error; }
    error = nativeApplyCalls(&ascensionSoulCalls);
    if (!error) error = nativeApplyCalls(&ascensionMaterialCalls);
    if (error) {
        nativeRestoreCalls(&ascensionMaterialCalls);
        nativeRestoreCalls(&ascensionSoulCalls);
    }
    return error;
}
