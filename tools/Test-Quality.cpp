// Read the installed EXE as data; never execute game code.
#include <initializer_list>
#include "../runtime/QualitySettings.cpp"
#include "../third_party/ds1-fps-unlock/src/dsr/live_clock.h"
extern "C" void setQualityOverlay(BOOL (*)(char *, size_t)) {}
extern "C" void setQualityFrame(void (*)(HWND, BOOL)) {}
extern "C" unsigned qualityButtons(void) { return 0; }
extern "C" { volatile LONG levelCap, eldenRingInputs; }
static int testPlayerLevel=120, lowerings, refund=5000;
extern "C" int playerLevel(void) { return testPlayerLevel; }
extern "C" int lowerLevel(int cap, BOOL apply)
{
    if (apply && refund>=0) { testPlayerLevel=cap; ++lowerings; }
    return refund;
}
static const BossSoulRecipe mockRecipes[] = {
    {701, 16000, "Soul of Sif", 3, {
        {BossSoulWeapon, 307000, "Greatsword of Artorias (True)"},
        {BossSoulWeapon, 311000, "Greatsword of Artorias (Cursed)"},
        {BossSoulWeapon, 1507000, "Greatshield of Artorias"}}},
    {709, 12000, "Guardian Soul", 0, {{0, 0, nullptr}}},
    {711, 18000, "Soul of Manus", 2, {
        {BossSoulWeapon, 9017000, "Manus Catalyst"},
        {BossSoulGoods, 3740, "Pursuers"}}}
};
static int mockSoulCounts[3] = {0, 0, 0};
static int mockBurnCalls = 0, mockLastBurned = -1;
static BOOL mockBurnFail = FALSE;
extern "C" const BossSoulRecipe *bossSoulRecipe(int index)
{
    return index >= 0 && index < 3 ? &mockRecipes[index] : nullptr;
}
extern "C" int listHeldBossSouls(int *indices, int *counts, int capacity)
{
    int n = 0;
    for (int i = 0; i < 3 && n < capacity; ++i) {
        if (mockSoulCounts[i] <= 0) continue;
        indices[n] = i; counts[n] = mockSoulCounts[i]; ++n;
    }
    return n;
}
extern "C" BOOL burnBossSoul(int index)
{
    ++mockBurnCalls; mockLastBurned = index;
    if (mockBurnFail || index < 0 || index >= 3 || mockSoulCounts[index] <= 0) return FALSE;
    --mockSoulCounts[index];
    return TRUE;
}
extern "C" BOOL qualityInputHealthy(void) { return TRUE; }
extern "C" DWORD initializeQualityInput(void) { return ERROR_SUCCESS; }
#define CHECK(x, message) do { if (!(x)) { fprintf(stderr,"FAIL: %s (%d)\n",message,__LINE__); return 1; } } while(0)
static int registerIndex,registerValue;
static void storeRegister(int index,int value) { registerIndex=index; registerValue=value; }
int wmain(int argc, wchar_t **argv)
{
    CHECK(argc == 3, "EXE and external temporary folder required");
    HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE, "read-only game file");
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    CHECK(mapping, "non-executable mapping");
    BYTE *image = (BYTE *)MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CHECK(image && supportedImage(image), "supported installed Steam build");
    BYTE *fixture = (BYTE *)VirtualAlloc(nullptr, kBuild.image_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    CHECK(fixture, "private fixture"); memcpy(fixture, image, kBuild.image_size);
    CHECK(!installDurability(fixture),"validate and install durability calls on fixture");
    BYTE bag[0x68]={}, item[0x1c]={};
    *(BYTE **)(bag+0x30)=item; *(int *)(bag+0x20)=1;
    durabilityCalls.target=(BYTE *)+[](BYTE *,int,int n)->BYTE { return (BYTE)n; };
    wearCalls.target=(BYTE *)+[](void *,int,int,int)->BYTE { return 7; };
    *(int *)(item+0x14)=5;
    CHECK(accumulateWear(bag,0,1,1)==7 && setDurability(bag,0,0)==0,"vanilla wear and acid");
    durabilityRework=true;
    CHECK(accumulateWear(bag,0,1,1)==1 && setDurability(bag,0,0)==1,"no wear and acid floor");
    struct Player { void **table; BYTE *bag; int result; };
    void *table[0x3b0/8+1]={};
    Player player{table,bag,-1};
    table[0x3b0/8]=(void *)+[](void *self,int slot,int delta) {
        auto *p=(Player *)self;
        p->result=setDurability(p->bag,slot,5+delta);
    };
    paySkillCost(&player,0,-5);
    CHECK(player.result==0 && setDurability(bag,0,0)==1,"skill can break weapon without affecting later acid");
    *(int *)(item+0x14)=0;
    CHECK(!setDurability(bag,0,0),"broken stays broken");
    durabilityRework=false;
    CHECK(!installAuraEffects(fixture),"validate and install aura call on fixture");
    static int shown; static BYTE world[0x70], character[0x400], *worldPointer=world;
    static int lastArguments;
    auraCalls.target=(BYTE *)+[](BYTE *,int,int,int,int,int,int,int,int,int endSfx,int endSound,BYTE silent) {
        ++shown; lastArguments=endSfx*100+endSound*10+silent;
    };
    *(BYTE **)(world+0x68)=character; worldGlobal=(uintptr_t)&worldPointer;
    auto show=[&](BYTE *slots,int visual) { shown=0; refreshVisual(slots,visual,1,2,3,4,5,6,7,8,9,1); return shown==1; };
    CHECK(!show(character+0x388,75) && !show(character+0x388,71) && !show(character+0x388,237),"ring glow hidden on the player");
    CHECK(show(character+0x388,2) && show(character+0x388,28) && show(character+0x388,157) && show(character+0x388,95),"ailments, weapon buffs, curse and Chameleon stay");
    CHECK(lastArguments==891,"all native arguments forwarded");
    CHECK(show(character,75),"other characters keep their glow");
    hideAuras=false; CHECK(show(character+0x388,75),"glow shown when turned off"); hideAuras=true;
    fixture[0x2ee3cc]^=1;
    CHECK(installAmmo(fixture)==ERROR_REVISION_MISMATCH,"changed ammo weapon-category check rejected");
    fixture[0x2ee3cc]^=1;
    BYTE ammoOriginal[5]; memcpy(ammoOriginal,fixture+0x35b144,5);
    CHECK(!installAmmo(fixture) && memcmp(ammoOriginal,fixture+0x35b144,5),"validate and install ammo call at 0x35b144");
    static int ammoChanges, ammoDelta;
    ammoCalls.target=(BYTE *)+[](BYTE *,int,int delta,BYTE,BYTE,BYTE)->int { ++ammoChanges; ammoDelta=delta; return 19; };
    ammoChanges=0; ammoDelta=0;
    CHECK(consumeAmmo(nullptr,0,-1,0,0,0)==1 && !ammoChanges,"arrows and bolts kept when enabled");
    keepAmmo=false;
    CHECK(consumeAmmo(nullptr,0,-3,0,0,0)==19 && ammoChanges==1 && ammoDelta==-3,"arrows and bolts consumed when turned off");
    keepAmmo=true;
    fixture[0x6dc690]^=1;
    CHECK(installAscension(fixture)==ERROR_REVISION_MISMATCH,"changed ascension material check rejected");
    fixture[0x6dc690]^=1;
    BYTE ascSoulOrig[5], ascMtrlOrig[5];
    memcpy(ascSoulOrig,fixture+0x6dc60a,5);
    memcpy(ascMtrlOrig,fixture+0x6dc67a,5);
    CHECK(!installAscension(fixture) && memcmp(ascSoulOrig,fixture+0x6dc60a,5) && memcmp(ascMtrlOrig,fixture+0x6dc67a,5),"validate and install ascension calls on fixture");
    static int vanillaSoulCalls, vanillaMtrlCalls, mockMtrlSetId;
    static BYTE mockWeaponRow[0x60];
    lookupWeaponParam=[](void *out,int id) {
        auto *r=(WeaponParamLookupResult *)out;
        r->id=id;
        memcpy(mockWeaponRow+0x58,&mockMtrlSetId,4);
        r->row=mockWeaponRow;
    };
    ascensionSoulCalls.target=(BYTE *)+[](void *,const DWORD *)->int { ++vanillaSoulCalls; return 200; };
    ascensionMaterialCalls.target=(BYTE *)+[](void *,int) { ++vanillaMtrlCalls; };
    for (int ms=100; ms<=900; ms+=100) {
        mockMtrlSetId=ms;
        DWORD h=(DWORD)(200000+ms);
        vanillaSoulCalls=0;
        CHECK(ascensionSoulCost(nullptr,&h)==0 && !vanillaSoulCalls,"path ascension costs 0 souls");
        vanillaMtrlCalls=0;
        consumeAscensionMaterial(nullptr,ms);
        CHECK(!vanillaMtrlCalls,"path ascension keeps upgrade material");
    }
    mockMtrlSetId=800;
    { DWORD h=200801; vanillaSoulCalls=0; CHECK(ascensionSoulCost(nullptr,&h)==200 && vanillaSoulCalls==1,"infused +1 still costs souls"); }
    { DWORD h=200806; vanillaSoulCalls=0; CHECK(ascensionSoulCost(nullptr,&h)==200 && vanillaSoulCalls==1,"infused +6 still costs souls"); }
    mockMtrlSetId=0;
    { DWORD h=200006; vanillaSoulCalls=0; CHECK(ascensionSoulCost(nullptr,&h)==200 && vanillaSoulCalls==1,"standard +6 still costs souls"); }
    { DWORD h=1330100; vanillaSoulCalls=0; CHECK(ascensionSoulCost(nullptr,&h)==200 && vanillaSoulCalls==1,"pyromancy flame still costs souls"); }
    mockMtrlSetId=1500;
    { DWORD h=406000; vanillaSoulCalls=0; CHECK(ascensionSoulCost(nullptr,&h)==200 && vanillaSoulCalls==1,"boss weapon forging still costs souls"); }
    mockMtrlSetId=800;
    { DWORD h=0x10000000u|10000u; vanillaSoulCalls=0; CHECK(ascensionSoulCost(nullptr,&h)==200 && vanillaSoulCalls==1,"armor upgrade still costs souls"); }
    for (int ms : {0, 1, 6, 11, 101, 406, 801, 1000, 1101, 1201, 1500, 2500, 6310}) {
        vanillaMtrlCalls=0;
        consumeAscensionMaterial(nullptr,ms);
        CHECK(vanillaMtrlCalls==1,"non-infusion upgrades and boss weapons still consume materials");
    }
    CHECK(resolveMenu(fixture)==ERROR_SUCCESS,"native opening signatures and original flag-manager reference validated");
    CHECK(qualityCameraPrepare(&camera,fixture)==ERROR_SUCCESS,"installed camera target instructions validated");
    CHECK(qualityCameraApply(&camera)==ERROR_SUCCESS && camera.applied==2,"both private camera sites patched");
    CHECK(qualityCameraRestore(&camera)==ERROR_SUCCESS && !camera.applied &&
        !memcmp(fixture+0x236ddf,qualityCameraOriginal[0],8) &&
        !memcmp(fixture+0x236edd,qualityCameraOriginal[1],8),"camera instructions restored exactly");
    QualityCamera rejected;
    fixture[0x236edd]^=1;
    CHECK(qualityCameraPrepare(&rejected,fixture)==ERROR_REVISION_MISMATCH && !rejected.code,"changed camera code rejected before patching");
    fixture[0x236edd]^=1;
    // Execute only our generated instructions and synthetic return code, never game code.
    DWORD old;
    CHECK(VirtualProtect(camera.code,4096,PAGE_READWRITE,&old),"prepare isolated camera harness");
    for (unsigned i=0;i<2;++i) {
        BYTE *stub=camera.code+i*64, *result=camera.code+128+i*16, *entry=camera.code+192+i*32;
        if (i) { const BYTE copy[]={0x0f,0x28,0xc1,0xc3}; memcpy(result,copy,4); }
        else *result=0xc3;
        unsigned end=i ? 17 : 21;
        int32_t rel=(int32_t)(result-(stub+end)); memcpy(stub+end-4,&rel,4);
        const BYTE setup[]={0x48,0x89,0xc8,0x0f,0x28,0xe9,0xe9,0,0,0,0};
        memcpy(entry,setup,sizeof(setup)); rel=(int32_t)(stub-(entry+11)); memcpy(entry+7,&rel,4);
    }
    CHECK(VirtualProtect(camera.code,4096,PAGE_EXECUTE_READ,&old) && FlushInstructionCache(GetCurrentProcess(),camera.code,256),"synthetic harness executable");
    float params[6]={4.0f,0,0,0,0,48.0f};
    auto distanceTarget=(float (*)(float *,float))(camera.code+192);
    auto fovTarget=(float (*)(float *,float))(camera.code+224);
    CHECK(distanceTarget(params,1)==4.0f && fovTarget(params+5,1)==48.0f,"default distance and absolute vertical FOV");
    qualityCameraDistance(&camera,150); qualityCameraFov(&camera,60);
    CHECK(distanceTarget(params,1)==6.0f && fovTarget(params+5,0.5f)==30.0f && params[0]==4.0f && params[5]==48.0f,
        "FOV degrees applied before radians conversion without altering shared parameters");
    params[5]=38.0f;
    CHECK(fovTarget(params+5,1)==60.0f,"selected FOV stays absolute across native area values");
    qualityCameraDistance(&camera,100); qualityCameraFov(&camera,48);
    CHECK(distanceTarget(params,1)==4.0f && fovTarget(params+5,1)==48.0f,"defaults restored without accumulation");
    for (unsigned value : qualityFovDegrees) {
        qualityCameraFov(&camera,value);
        CHECK(fovTarget(params+5,1)==(float)value,"every FOV option reaches native target exactly");
    }
    qualityCameraFov(&camera,48);
    for (unsigned value : qualityDistances) {
        qualityCameraDistance(&camera,value);
        CHECK(distanceTarget(params,1)==4.0f*(value/100.0f),"every distance option reaches native target");
    }
    qualityCameraDistance(&camera,100);
    auto checkSteps=[](const auto &values,unsigned fallback) {
        unsigned current=values[0];
        for (unsigned value : values) {
            if (value!=current) return false;
            current=qualityNext(values,current,1,fallback);
        }
        const size_t count=sizeof(values)/sizeof(values[0]);
        if (current!=values[count-1]) return false;
        for (size_t i=count;i>0;--i) {
            if (current!=values[i-1]) return false;
            current=qualityNext(values,current,-1,fallback);
        }
        return current==values[0] && qualityNext(values,999,1,fallback)==fallback;
    };
    CHECK(checkSteps(qualityFpsLimits,60) && checkSteps(qualityFovDegrees,48) && checkSteps(qualityDistances,100),
        "all requested options traverse forward/backward with clamped endpoints");
    CHECK(!qualityValid(qualityFovDegrees,50) && !qualityValid(qualityFovDegrees,100) &&
        !qualityValid(qualityDistances,95) && !qualityValid(qualityDistances,210),"unsupported saved values rejected");
    BYTE openingOriginal[5]; memcpy(openingOriginal,fixture+0x66f075,5);
    CHECK(nativeApplyCalls(&openingHook)==ERROR_SUCCESS && memcmp(openingOriginal,fixture+0x66f075,5),"private Start-opening call redirected");
    CHECK(nativeRestoreCalls(&openingHook)==ERROR_SUCCESS && !memcmp(openingOriginal,fixture+0x66f075,5),"Start-opening call restored");
    setRegister=storeRegister;
    selectOpeningCategory(0x4b,0);
    CHECK(registerIndex==0x4b && registerValue==1,"opening Start selects Equipment in its native second slot");
    selectOpeningCategory(0x4b,0);
    CHECK(registerValue==1,"reopening Start selects Equipment again");
    selectOpeningCategory(0x4b,2);
    CHECK(registerValue==2,"non-opening selection values pass through");
    selectOpeningCategory(8,0);
    CHECK(registerIndex==8 && registerValue==0,"other registers pass through");
    fixture[0x66f070]^=1;
    CHECK(resolveMenu(fixture)==ERROR_REVISION_MISMATCH,"changed Start-opening code rejected"); fixture[0x66f070]^=1;
    ((IMAGE_NT_HEADERS64 *)(fixture + ((IMAGE_DOS_HEADER *)fixture)->e_lfanew))->FileHeader.TimeDateStamp ^= 1;
    CHECK(!supportedImage(fixture), "unsupported build rejected");
    LiveFpsClock clock;
    CHECK(clock.sample(1000,900,60)==1000 && clock.sample(1600,900,60)==1600,"native clock");
    CHECK(clock.sample(1600,900,120)==1600 && clock.sample(2200,900,120)==2800,"120 transition continuous");
    CHECK(clock.sample(2200,900,30)==2800 && clock.sample(2800,900,30)==3100,"30 transition continuous");
    CHECK(clock.sample(3000,2900,240)==3000,"game clock reset reanchors");
    CHECK(qualityDefaultFps==60 && !qualityValidFps(240) && !qualityValidFps(999),"default and invalid saved value");
    int cap=1;
    for (int expected : {5,10,15}) { cap=nextLevelCap(cap,5,713); CHECK(cap==expected,"cap steps of 5"); }
    CHECK(nextLevelCap(5,-5,713)==1 && nextLevelCap(1,-5,713)==1 && nextLevelCap(60,-100,713)==1,"lowest cap");
    CHECK(nextLevelCap(710,5,713)==0 && nextLevelCap(615,100,713)==0 && nextLevelCap(610,100,713)==710,"no cap above the highest level");
    CHECK(nextLevelCap(0,5,713)==0 && nextLevelCap(0,-5,713)==710 && nextLevelCap(0,-100,713)==615 && nextLevelCap(0,-5,838)==835,"back from no cap");
    CreateDirectoryW(argv[2], nullptr);
    CHECK(swprintf(settingsPath,MAX_PATH,L"%ls\\quality.ini",argv[2])>0,"fixture settings path");
    CHECK(GetPrivateProfileIntW(L"Quality",L"FPSLimit",qualityDefaultFps,settingsPath)==60,"fresh FPS setting defaults to 60");
    CHECK(saveSetting(L"FOVPercent",125) && saveSetting(L"CameraDistancePercent",95),"legacy settings fixture");
    loadSettings();
    CHECK(fovDegrees==48 && distancePercent==100 && fovTarget(params+5,1)==48.0f,"legacy FOV units and invalid distance fall back to defaults");
    CHECK(saveSetting(L"FOVDegrees",64) && saveSetting(L"CameraDistancePercent",275),"write new saved camera units");
    loadSettings();
    CHECK(fovDegrees==64 && distancePercent==275 && fovTarget(params+5,1)==64.0f && distanceTarget(params,1)==11.0f,"saved settings reload and apply with new units");
    CHECK(saveSetting(L"FOVDegrees",48) && saveSetting(L"CameraDistancePercent",100),"restore fixture defaults");
    loadSettings();
    volatile LONG word=0; fpsStatus.store(1); g_target_fps.store(120);
    auto tick=[&](ULONGLONG now,unsigned buttons,bool alive=true,bool healthy=true,bool focused=true,uintptr_t character=42) {
        tickPanel(now,&word,character,alive,healthy,focused,buttons);
    };
    tick(1000,0); CHECK(flag(&word,readyFlag) && !qualityCapture(),"healthy closed panel advertises availability without capture");
    setFlag(&word,requestFlag,true); tick(1010,8);
    char text[768]; CHECK(qualityText(text,sizeof(text)) && strstr(text,"FPS < 120 >") && qualityCapture() && g_external_menu_active.load(),"bridge opens the reference-style panel");
    CHECK(strstr(text,"FOV (Y axis) < 48\xB0 (default) >") && strstr(text,"Camera Distance < 100% (default) >") &&
        !strstr(text,"120 (default)"),"default suffixes only on the requested default values");
    g_target_fps.store(60);
    CHECK(qualityText(text,sizeof(text)) && strstr(text,"FPS < 60 (default) >"),"FPS default suffix");
    g_target_fps.store(120);
    CHECK(g_target_fps.load()==120,"opening held button does not leak into panel");
    CHECK(!strstr(text,"D-pad") && !strstr(text,"Back:"),"requested instruction line removed");
    tick(1020,0); tick(1030,4); CHECK(g_target_fps.load()==60,"left lowers cap");
    tick(1040,4); CHECK(g_target_fps.load()==60,"held button respects repeat delay");
    tick(1400,4); CHECK(g_target_fps.load()==30,"held left repeats after delay");
    tick(1600,4); CHECK(g_target_fps.load()==30,"minimum stays 30");
    for (unsigned fps : {60u,120u}) {
        tick(1700+fps,0); tick(1710+fps,8);
        CHECK(g_target_fps.load()==fps && GetPrivateProfileIntW(L"Quality",L"FPSLimit",0,settingsPath)==fps,"right increases and persists cap");
    }
    tick(2100,0); tick(2110,8); CHECK(g_target_fps.load()==120,"maximum stays 120");
    tick(2120,0); tick(2130,4,true,true,false); CHECK(g_target_fps.load()==120,"unfocused panel ignores buttons");
    wchar_t saved[MAX_PATH]; wcscpy(saved,settingsPath);
    swprintf(settingsPath,MAX_PATH,L"%ls\\missing\\quality.ini",argv[2]); tick(2140,0); tick(2150,4);
    CHECK(saveFailed && g_target_fps.load()==120 && qualityText(text,sizeof(text)) && strstr(text,"Could not save"),"failed save leaves active cap and shows error"); wcscpy(settingsPath,saved);
    tick(2151,0); tick(2152,2);
    CHECK(selectedRow==1 && qualityText(text,sizeof(text)) && strstr(text,"> FOV (Y axis) < 48\xB0 (default) >"),"down selects FOV");
    tick(2153,0); tick(2154,8);
    CHECK(fovDegrees==52 && GetPrivateProfileIntW(L"Quality",L"FOVDegrees",0,settingsPath)==52 &&
        fovTarget(params+5,1)==52.0f,"FOV changes persist and update the live target");
    tick(2155,0); tick(2156,2); tick(2157,0); tick(2158,4);
    CHECK(selectedRow==2 && distancePercent==90 && GetPrivateProfileIntW(L"Quality",L"CameraDistancePercent",0,settingsPath)==90 &&
        distanceTarget(params,1)==3.6f,"camera distance changes independently and persists");
    swprintf(settingsPath,MAX_PATH,L"%ls\\missing\\quality.ini",argv[2]);
    tick(2159,0); tick(2160,8);
    CHECK(saveFailed && distancePercent==90 && distanceTarget(params,1)==3.6f,"failed camera save preserves live value");
    wcscpy(settingsPath,saved);
    tick(2161,0); tick(2162,1);
    CHECK(selectedRow==1,"up selects previous row");
    tick(2161,0); tick(2162,2); tick(2161,0); tick(2162,2);
    CHECK(selectedRow==3 && qualityText(text,sizeof(text)) && strstr(text,"> Durability Rework < Off (default) >"),"wear defaults off");
    tick(2161,0); tick(2162,8);
    CHECK(qualityText(text,sizeof(text)) && strstr(text,"Crystal weapons") && strstr(text,"break on death."),"show durability rules when enabled");
    CHECK(durabilityRework && GetPrivateProfileIntW(L"Quality",L"Durability Rework",0,settingsPath)==1,"persist durability");
    tick(2161,0); tick(2162,4);
    CHECK(!durabilityRework,"restore normal wear");
    tick(2161,0); tick(2162,2);
    CHECK(selectedRow==auraRow && hideAuras && qualityText(text,sizeof(text)) && strstr(text,"> Hide Aura Effects < On (default) >") && strstr(text,"around your character"),"auras hidden by default");
    tick(2161,0); tick(2162,4);
    CHECK(!hideAuras && !GetPrivateProfileIntW(L"Quality",L"Hide Aura Effects",1,settingsPath) && qualityText(text,sizeof(text)) && strstr(text,"Hide Aura Effects < Off >"),"persist visible auras");
    loadSettings(); CHECK(!hideAuras,"visible auras reload");
    tick(2161,0); tick(2162,8); CHECK(hideAuras,"hide auras again");
    tick(2161,0); tick(2162,2);
    CHECK(selectedRow==ammoRow && keepAmmo && qualityText(text,sizeof(text)) && strstr(text,"> Arrows & Bolts aren't consumed < On (default) >") && strstr(text,"at least 1 equipped"),"ammo kept by default");
    tick(2161,0); tick(2162,4);
    CHECK(!keepAmmo && !GetPrivateProfileIntW(L"Quality",L"Arrows & Bolts aren't consumed",1,settingsPath) && qualityText(text,sizeof(text)) && strstr(text,"Arrows & Bolts aren't consumed < Off >"),"persist ammo consumption");
    loadSettings(); CHECK(!keepAmmo,"ammo off reloads");
    tick(2161,0); tick(2162,8); CHECK(keepAmmo,"keep ammo again");
    tick(2161,0); tick(2162,2);
    CHECK(selectedRow==eldenRow && !eldenRingInputs && qualityText(text,sizeof(text)) && strstr(text,"> Elden Ring Inputs+ < Off (default) >") && strstr(text,"tap Y"),"Elden Ring inputs off by default");
    tick(2161,0); tick(2162,8);
    CHECK(eldenRingInputs && GetPrivateProfileIntW(L"Quality",L"Elden Ring Inputs+",0,settingsPath)==1 && qualityText(text,sizeof(text)) && strstr(text,"Elden Ring Inputs+ < On >"),"persist Elden Ring inputs");
    eldenRingInputs=0; loadSettings(); CHECK(eldenRingInputs,"Elden Ring inputs reload");
    tick(2161,0); tick(2162,4); CHECK(!eldenRingInputs,"Elden Ring inputs off again");
    tick(2161,0); tick(2162,2);
    CHECK(selectedRow==capRow && levelCap==100 && qualityText(text,sizeof(text)) && strstr(text,"> Level Cap < 100 (default) >"),"cap defaults to 100");
    auto tap=[&](unsigned button) { tick(2161,0); tick(2162,button); return qualityText(text,sizeof(text)); };
    auto savedCap=[&]() { return (int)GetPrivateProfileIntW(L"Quality",L"Level Cap",-1,settingsPath); };
    CHECK(tap(8) && tap(64) && strstr(text,"Level Cap < 205 >") && strstr(text,"Not active yet") && levelCap==100 && savedCap()==-1,"changes wait for confirmation");
    tap(1); tap(2);
    CHECK(tap(0) && strstr(text,"Level Cap < 100 (default) >"),"leaving the row discards an unconfirmed cap");
    CHECK(tap(64) && tap(128) && levelCap==200 && savedCap()==200 && !askingLower && !lowerings,"confirm a cap above the player's level");
    CHECK(tap(32) && tap(128) && askingLower && strstr(text,"> No\n  Yes") && strstr(text,"from 120 to 100 and refunds 5000 souls") && levelCap==200,"ask before lowering, starting at No");
    CHECK(tap(128) && !askingLower && !lowerings && levelCap==200 && editedCap==100,"No changes nothing");
    CHECK(tap(128) && tap(2) && tap(16) && !askingLower && editing && !lowerings && levelCap==200,"Back changes nothing");
    swprintf(settingsPath,MAX_PATH,L"%ls\\missing\\quality.ini",argv[2]);
    CHECK(tap(128) && tap(2) && tap(128) && saveFailed && !lowerings && levelCap==200,"failed save doesn't lower the level");
    wcscpy(settingsPath,saved);
    CHECK(tap(128) && tap(2),"prompt"); refund=-1;
    CHECK(tap(128) && saveFailed && !lowerings && levelCap==200 && savedCap()==200,"cap unchanged when lowering became impossible"); refund=5000;
    CHECK(tap(128) && tap(2) && strstr(text,"  No\n> Yes") && tap(128) && lowerings==1 && testPlayerLevel==100 && levelCap==100 && savedCap()==100,"Yes lowers the level");
    for (int i=0;i<7;++i) tap(64);
    CHECK(strstr(text,"Level Cap < None >") && tap(128) && !levelCap && savedCap()==0,"no cap");
    loadSettings(); CHECK(!levelCap,"no cap reloads");
    CHECK(saveSetting(L"Level Cap",714),"invalid cap fixture"); loadSettings(); CHECK(levelCap==100,"invalid cap falls back to default");
    tick(2161,0); tick(2162,2);
    CHECK(selectedRow==cycleRow && qualityText(text,sizeof(text)) && strstr(text,"> New Game < - >") && strstr(text,"Reload the area"),"cycle unavailable without a loaded character");
    BYTE gameData[0x80]={}, session[0xb90]={};
    *(BYTE **)gameDataGlobal=gameData; *(BYTE **)sessionGlobal=session;
    int &clearCount=*(int *)(gameData+0x78);
    auto press=[&](unsigned button) { tick(2161,0); tick(2162,button); };
    press(4); CHECK(clearCount==0 && qualityText(text,sizeof(text)) && strstr(text,"New Game < NG >"),"cycle stops at NG");
    for (int i=1;i<=8;++i) { press(8); CHECK(clearCount==(i<6 ? i : 6),"cycle rises to NG+6"); }
    CHECK(qualityText(text,sizeof(text)) && strstr(text,"New Game < NG+6 >"),"cycle label");
    clearCount=7; press(8); CHECK(clearCount==7,"native NG+7 is kept"); press(4); CHECK(clearCount==6,"left lowers cycle");
    session[0xb88]=1; press(4);
    CHECK(clearCount==6 && qualityText(text,sizeof(text)) && strstr(text,"New Game < NG+6 >"),"another player's world shows the host's cycle read-only");
    for (unsigned i=1;i<cycleRow;++i) press(1);
    CHECK(selectedRow==1,"return to FOV");
    fpsStatus.store(-1); tick(2163,0); tick(2164,8);
    CHECK(fovDegrees==56,"camera controls remain independent of FPS module failure"); fpsStatus.store(1);
    tick(2165,0); tick(2170,16);
    CHECK(flag(&word,doneFlag) && !qualityText(text,sizeof(text)) && qualityCapture(),"Back signals ESD completion and hides panel immediately");
    setFlag(&word,requestFlag,false); setFlag(&word,doneFlag,false); tick(2340,16);
    CHECK(!qualityCapture() && !editing && !g_external_menu_active.load(),"capture drains then releases after Back");
    setFlag(&word,requestFlag,true); tick(2400,0); tick(2410,0,false);
    CHECK(!editing && flag(&word,doneFlag) && !flag(&word,readyFlag),"death exits safely");
    setFlag(&word,requestFlag,false); setFlag(&word,doneFlag,false); tick(2600,0);
    setFlag(&word,requestFlag,true); tick(2610,0); tick(2620,0,true,false);
    CHECK(!editing && flag(&word,doneFlag) && !flag(&word,readyFlag),"renderer or input failure exits safely");
    setFlag(&word,requestFlag,false); setFlag(&word,doneFlag,false); tick(2800,0);
    setFlag(&word,requestFlag,true); tick(2810,0); setFlag(&word,requestFlag,false); tick(2820,0);
    CHECK(!editing && !qualityText(text,sizeof(text)),"ESD interruption closes panel without a leftover overlay");
    setFlag(&word,requestFlag,true); tick(3000,0,true,true,true,99);
    CHECK(!editing && !flag(&word,requestFlag) && !flag(&word,doneFlag),"loading or character replacement clears stale bridge state");
    tick(3200,0,true,true,true,99); CHECK(!qualityCapture(),"capture released after interruption");
    // Optimize Armor bonfire panel: defaults, D-pad 1%/0.1x, LB/RB 10%/1.0x, INI persistence.
    char armorText[2048];
    setFlag(&word,armorRequestFlag,true); tick(3400,0,true,true,true,99);
    CHECK(editing && armorMode && qualityText(armorText,sizeof(armorText)) &&
        strstr(armorText,"Optimize Armor") && strstr(armorText,"Base: Physical Defense (1.0x)") &&
        strstr(armorText,"> Equip Weight < 50% (default) >") && strstr(armorText,"Poise < 1.0x (default) >") &&
        strstr(armorText,"Status Resistances (average) < 0.1x (default) >"),
        "armor panel opens with researched defaults");
    tick(3410,0,true,true,true,99); tick(3420,4,true,true,true,99);
    CHECK(armorTargetPercent==49 && GetPrivateProfileIntW(L"OptimizeArmor",L"EquipWeightPercent",0,settingsPath)==49,"D-pad left lowers equip weight by 1%");
    tick(3430,0,true,true,true,99); tick(3440,32,true,true,true,99);
    CHECK(armorTargetPercent==39 && GetPrivateProfileIntW(L"OptimizeArmor",L"EquipWeightPercent",0,settingsPath)==39,"LB lowers equip weight by 10%");
    tick(3450,0,true,true,true,99); tick(3460,64,true,true,true,99);
    CHECK(armorTargetPercent==49,"RB raises equip weight by 10%");
    tick(3470,0,true,true,true,99); tick(3480,2,true,true,true,99); // Row 1: Strike
    tick(3490,0,true,true,true,99); tick(3500,8,true,true,true,99);
    CHECK(armorStatTenths[0]==4,"D-pad right raises multiplier by 0.1x");
    tick(3510,0,true,true,true,99); tick(3520,64,true,true,true,99);
    CHECK(armorStatTenths[0]==14,"RB raises multiplier by 1.0x");
    tick(3530,0,true,true,true,99); tick(3540,32,true,true,true,99);
    CHECK(armorStatTenths[0]==4,"LB lowers multiplier by 1.0x");
    loadSettings();
    CHECK(armorTargetPercent==49 && armorStatTenths[0]==4,"armor settings reload from quality.ini");
    tick(3541,0,true,true,true,99); tick(3542,256,true,true,true,99);
    CHECK(armorTargetPercent==50 && armorStatTenths[0]==3,"Y / R resets armor settings to defaults");
    loadSettings();
    CHECK(armorTargetPercent==50 && armorStatTenths[0]==3,"reset armor defaults persist across reload");
    tick(3550,0,true,true,true,99); tick(3560,16,true,true,true,99);
    CHECK(!editing && !armorMode && flag(&word,doneFlag),"Back closes armor panel");
    setFlag(&word,armorRequestFlag,false); setFlag(&word,doneFlag,false); tick(3750,0,true,true,true,99);
    // Burn Boss Souls panel flow: empty inventory, cycling with D-pad left/right, burning with A, closing with B.
    char burnText[1024];
    setFlag(&word,burnRequestFlag,true); tick(3800,0,true,true,true,99);
    CHECK(burning && qualityCapture() && qualityText(burnText,sizeof(burnText)) && strstr(burnText,"No boss souls in inventory."),"empty Burn Boss Souls panel");
    tick(3810,128,true,true,true,99); CHECK(!mockBurnCalls,"A does nothing when no boss souls are held");
    tick(3820,16,true,true,true,99); CHECK(!burning && flag(&word,doneFlag),"B exits empty Burn Boss Souls panel");
    setFlag(&word,burnRequestFlag,false); setFlag(&word,doneFlag,false); tick(4000,0,true,true,true,99);
    mockSoulCounts[0]=2; mockSoulCounts[1]=1; mockSoulCounts[2]=1;
    setFlag(&word,burnRequestFlag,true); tick(4010,0,true,true,true,99);
    CHECK(burning && qualityText(burnText,sizeof(burnText)) && strstr(burnText,"< Soul of Sif x2 (1/3) >") && strstr(burnText,"Souls: +16000") && strstr(burnText,"Greatshield of Artorias"),"first held boss soul shown with souls and items");
    tick(4020,8,true,true,true,99);
    CHECK(qualityText(burnText,sizeof(burnText)) && strstr(burnText,"< Guardian Soul (2/3) >") && strstr(burnText,"Items: None"),"right switches to next boss soul");
    tick(4030,0,true,true,true,99); tick(4040,8,true,true,true,99);
    CHECK(qualityText(burnText,sizeof(burnText)) && strstr(burnText,"< Soul of Manus (3/3) >") && strstr(burnText,"Pursuers"),"right switches to Manus");
    tick(4050,0,true,true,true,99); tick(4060,8,true,true,true,99);
    CHECK(qualityText(burnText,sizeof(burnText)) && strstr(burnText,"< Soul of Sif x2 (1/3) >"),"right wraps to first");
    tick(4070,0,true,true,true,99); tick(4080,4,true,true,true,99);
    CHECK(qualityText(burnText,sizeof(burnText)) && strstr(burnText,"< Soul of Manus (3/3) >"),"left wraps to last");
    tick(4090,0,true,true,true,99); tick(4100,128,true,true,true,99);
    CHECK(mockLastBurned==2 && mockSoulCounts[2]==0 && qualityText(burnText,sizeof(burnText)) && strstr(burnText,"Burned Soul of Manus (+18000 souls).") && strstr(burnText,"< Guardian Soul (2/2) >"),"A burns selected soul and clamps index");
    tick(4110,0,true,true,true,99); tick(4120,4,true,true,true,99);
    CHECK(qualityText(burnText,sizeof(burnText)) && strstr(burnText,"< Soul of Sif x2 (1/2) >") && !strstr(burnText,"Burned"),"switching clears status");
    tick(4130,0,true,true,true,99); tick(4140,128,true,true,true,99);
    CHECK(mockLastBurned==0 && mockSoulCounts[0]==1 && qualityText(burnText,sizeof(burnText)) && strstr(burnText,"< Soul of Sif (1/2) >"),"burning one copy of a stack stays on the same soul");
    tick(4150,0,true,true,true,99); tick(4160,128,true,true,true,99);
    tick(4170,0,true,true,true,99); tick(4180,128,true,true,true,99);
    CHECK(!heldSoulCount && qualityText(burnText,sizeof(burnText)) && strstr(burnText,"No boss souls in inventory.") && strstr(burnText,"Burned Guardian Soul (+12000 souls)."),"burning last soul shows empty state with status");
    tick(4190,0,true,true,true,99); tick(4200,16,true,true,true,99);
    CHECK(!burning && flag(&word,doneFlag),"B closes Burn Boss Souls panel");
    // Simultaneous Cancel + Confirm closes without burning.
    setFlag(&word,burnRequestFlag,false); setFlag(&word,doneFlag,false); tick(4400,0,true,true,true,99);
    mockSoulCounts[0]=1; int burnsBefore=mockBurnCalls;
    setFlag(&word,burnRequestFlag,true); tick(4410,0,true,true,true,99);
    tick(4420,16|128,true,true,true,99);
    CHECK(!burning && flag(&word,doneFlag) && mockBurnCalls==burnsBefore && mockSoulCounts[0]==1,"simultaneous B+A closes without burning");
    DeleteFileW(saved); VirtualFree(fixture,0,MEM_RELEASE); UnmapViewOfFile(image); CloseHandle(mapping); CloseHandle(file);
    puts("PASS: camera target signatures, executable scaling stubs, defaults/bounds, row selection, persistence/failure handling, New Game cycle; Equipment default on Start opening/reopening, reference panel bridge, FPS limits/persistence, Back/death/loading/render failure cleanup, input release, signatures and live clock.");
    return 0;
}
