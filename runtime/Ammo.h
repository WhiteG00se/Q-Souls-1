#pragma once
// Keeps arrows, greatarrows and bolts when firing without affecting dropping,
// selling or storing them in the Bottomless Box.
std::atomic<bool> keepAmmo{true};
NativeCalls ammoCalls{};

int consumeAmmo(BYTE *equip, int index, int delta, BYTE forceRemove, BYTE arg5, BYTE arg6)
{
    if (keepAmmo.load()) return 1;
    using Change = int (*)(BYTE *, int, int, BYTE, BYTE, BYTE);
    return ((Change)ammoCalls.target)(equip, index, delta, forceRemove, arg5, arg6);
}

DWORD installAmmo(BYTE *image)
{
    // Confirm the weapon-category check in the ranged-attack ammo path.
    if (memcmp(image + 0x2ee3cc, "\x0f\xb6\x88\xe2\x00\x00\x00", 7)) return ERROR_REVISION_MISMATCH;
    ammoCalls.target = image + 0x749310;
    ammoCalls.callback = (void *)consumeAmmo;
    ammoCalls.sites[0] = image + 0x35b144;
    ammoCalls.count = 1;
    DWORD error = nativePrepareSites(&ammoCalls);
    return error ? error : nativeApplyCalls(&ammoCalls);
}
