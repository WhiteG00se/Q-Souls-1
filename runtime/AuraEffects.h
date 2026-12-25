#pragma once
// Hides the lasting glow of rings, gear and buffs around the local player. Only the visual of
// a special effect is held back, so its HUD icon and gameplay stay.
std::atomic<bool> hideAuras{true};
NativeCalls auraCalls{};

// SpEffectVfxParam rows of beneficial auras. Ailments, weapon buffs and transformations are
// left out, and so is Transient Curse (157), which has no HUD icon.
bool isAura(int visual)
{
    static const BYTE auras[]={
        8,9,           // Hidden Body and Ring of Fog, Tranquil Walk of Peace (caster)
        29,40,41,      // Magic Barrier, Great Magic Barrier, Flash Sweat
        47,54,         // Fall Control, Hush and Slumbering Dragoncrest Ring
        48,49,         // Tearstone Rings
        50,52,67,68,   // HP and spell regeneration
        69,133,        // Escape Death, Seek Guidance
        70,71,72,73,74,75,76,77, // Resistances, Dragoncrest Rings, Cloranthy Ring, Silver Serpent Ring
        155,170,200,202, // Wolf Ring, Karmic Justice, Power Within, Dragon Torso Stone
        237            // Calamity Ring
    };
    return memchr(auras,visual,sizeof(auras))!=nullptr;
}

// The game repeats this call every frame and ends a visual that is no longer refreshed.
void refreshVisual(BYTE *slots,int visual,int dummy,int sfx,int sound,int startDummy,int startSfx,int startSound,
                   int endDummy,int endSfx,int endSound,BYTE silent)
{
    if (hideAuras.load() && isAura(visual) && (uintptr_t)slots==pointer(pointer(worldGlobal)+0x68)+0x388) return;
    using Refresh=void (*)(BYTE *,int,int,int,int,int,int,int,int,int,int,BYTE);
    ((Refresh)auraCalls.target)(slots,visual,dummy,sfx,sound,startDummy,startSfx,startSound,endDummy,endSfx,endSound,silent);
}

DWORD installAuraEffects(BYTE *image)
{
    // The effect's visual ID, and the character's visual slots.
    if (memcmp(image+0x330bc2,"\x44\x0f\xb6\xb8\x56\x01\x00\x00",8) ||
        memcmp(image+0x330bd1,"\x48\x8d\x8f\x88\x03\x00\x00",7)) return ERROR_REVISION_MISMATCH;
    auraCalls.target=image+0x80c210;
    auraCalls.callback=(void *)refreshVisual;
    auraCalls.sites[0]=image+0x330c2e;
    auraCalls.count=1;
    DWORD error=nativePrepareSites(&auraCalls);
    return error ? error : nativeApplyCalls(&auraCalls);
}
