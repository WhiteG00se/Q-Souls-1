#pragma once
#include "ArmorOptimizer.h"

extern "C" {
volatile LONG armorTargetPercent = ArmorTargetDefault;
volatile LONG armorStatTenths[ArmorStatCount] = ARMOR_DEFAULT_TENTHS;
}

namespace {
struct ArmorStatDef {
    const char *label;
    const wchar_t *key;
};

constexpr ArmorStatDef armorStats[ArmorStatCount] = {
    {"Strike Defense", L"Strike"},
    {"Slash Defense", L"Slash"},
    {"Thrust Defense", L"Thrust"},
    {"Magic Defense", L"Magic"},
    {"Fire Defense", L"Fire"},
    {"Lightning Defense", L"Lightning"},
    {"Poise", L"Poise"},
    {"Bleed Resistance", L"Bleed"},
    {"Poison Resistance", L"Poison"},
    {"Curse Resistance", L"Curse"}
};

constexpr unsigned armorRowCount = 1 + ArmorStatCount;

void loadArmorSettings(const wchar_t *path)
{
    int target = GetPrivateProfileIntW(L"OptimizeArmor", L"EquipWeightPercent", ArmorTargetDefault, path);
    InterlockedExchange(&armorTargetPercent, target >= ArmorTargetMin && target <= ArmorTargetMax ? target : ArmorTargetDefault);
    for (int i = 0; i < ArmorStatCount; ++i) {
        wchar_t raw[32] = {};
        GetPrivateProfileStringW(L"OptimizeArmor", armorStats[i].key, L"", raw, ARRAYSIZE(raw), path);
        InterlockedExchange(&armorStatTenths[i], parseArmorTenths(raw, armorDefaultTenths[i]));
    }
}

bool saveArmorValue(const wchar_t *path, unsigned row, int value)
{
    if (!writableFilePath(path)) return false;
    wchar_t text[16];
    if (!row) swprintf(text, ARRAYSIZE(text), L"%d", value);
    else swprintf(text, ARRAYSIZE(text), L"%d.%d", value / 10, value % 10);
    return WritePrivateProfileStringW(L"OptimizeArmor", row ? armorStats[row - 1].key : L"EquipWeightPercent", text, path) != FALSE;
}

bool moveArmorSetting(const wchar_t *path, unsigned row, int delta)
{
    if (row >= armorRowCount) return true;
    int current = row ? InterlockedCompareExchange(&armorStatTenths[row - 1], 0, 0) :
        InterlockedCompareExchange(&armorTargetPercent, 0, 0);
    int next = row ? clampArmorTenths(current + delta) : clampArmorTarget(current + delta);
    if (next == current) return true;
    if (!saveArmorValue(path, row, next)) return false;
    if (!row) InterlockedExchange(&armorTargetPercent, next);
    else InterlockedExchange(&armorStatTenths[row - 1], next);
    return true;
}

bool resetArmorSettings(const wchar_t *path)
{
    if (!writableFilePath(path)) return false;
    if (!WritePrivateProfileStringW(L"OptimizeArmor", nullptr, nullptr, path)) return false;
    InterlockedExchange(&armorTargetPercent, ArmorTargetDefault);
    for (int i = 0; i < ArmorStatCount; ++i)
        InterlockedExchange(&armorStatTenths[i], armorDefaultTenths[i]);
    return true;
}

void formatArmorPanel(char *text, size_t capacity, unsigned row, bool failed)
{
    int target = InterlockedCompareExchange(&armorTargetPercent, 0, 0);
    int written = snprintf(text, capacity, "Optimize Armor\nBase: Physical Defense (1.0x)\n\n%sEquip Weight < %d%%%s >",
        row == 0 ? "> " : "  ", target, target == ArmorTargetDefault ? " (default)" : "");
    for (unsigned i = 0; i < ArmorStatCount && written > 0 && (size_t)written < capacity; ++i) {
        int tenths = InterlockedCompareExchange(&armorStatTenths[i], 0, 0);
        written += snprintf(text + written, capacity - (size_t)written, "\n%s%s < %d.%dx%s >",
            row == i + 1 ? "> " : "  ", armorStats[i].label, tenths / 10, tenths % 10,
            tenths == armorDefaultTenths[i] ? " (default)" : "");
    }
    if (written > 0 && (size_t)written < capacity) {
        const char *status = failed ? "Could not save. Setting unchanged." :
            "D-pad: 1% / 0.1x. LB/RB or PgDn/PgUp: 10% / 1.0x. Y / R: Reset defaults. SELECT on Equipment screen.";
        snprintf(text + written, capacity - (size_t)written, "\n\n%s", status);
    }
}
}
