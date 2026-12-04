#include <mod/amlmod.h>
#include <mod/logger.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <cmath>

MYMOD(net.zaydcorp.gtasa.fishing, ZaydCorp Fishing, 4.0.0, Zayd Corp)

uintptr_t pGTASA = 0;
void  (*PlayerPed_ProcessControl_orig)(void* self);
void  (*DrawFrontEnd_orig)(void* self);
void  (*CHud_Draw_orig)();

void* (*FindPlayerPed)(int) = nullptr;
bool  (*GetWaterLevel)(float, float, float, float*, float*, float*) = nullptr;
void  (*SetHelpMsg)(const uint16_t*, bool, bool, bool) = nullptr;
void  (*AddMessageJumpQ)(const uint16_t* text, uint32_t timeMs, uint16_t flag, bool bPreviousBrief) = nullptr;

// Font & HUD Drawing
void  (*Font_PrintString)(float x, float y, const uint16_t* text) = nullptr;
void  (*Font_SetScale)(float w, float h) = nullptr;
void  (*Font_SetColor)(uint32_t* rgba) = nullptr;
void  (*Font_SetDropShadowPosition)(short pos) = nullptr;
void  (*Font_SetDropColor)(uint32_t* rgba) = nullptr;
void  (*Font_SetFontStyle)(short style) = nullptr;

// Entities, Bones & Camera
void* (*CreateObj)(int) = nullptr;
void  (*WorldAdd)(void*) = nullptr;
void  (*WorldRemove)(void*) = nullptr;
void  (*EntityDel)(void*) = nullptr;
void  (*GetBonePos)(void*, float*, int, bool) = nullptr;
void  (*ReqModel)(int, int) = nullptr;
void  (*LoadModels)(bool) = nullptr;
void  (*CamTakeCtrl)(void*, void*, short, short, int) = nullptr;
void  (*CamSetPos)(void*, float*, float*) = nullptr;
void  (*CamRestore)(void*) = nullptr;

enum FishState {
    ST_IDLE = 0,
    ST_CUTSCENE_HOLD,
    ST_CUTSCENE_TOSS,
    ST_WAITING_BITE,
    ST_REELING_MINIGAME,
    ST_COOLDOWN
};

FishState gState = ST_IDLE;
float gTimer = 0.0f;
float gBiteTarget = 0.0f;
float gReelProgress = 0.0f;
float gTossStartPos[3] = {0};
float gTossVel[3] = {0};
int   gTotalCaught = 0;
int   gStreak = 0;
bool  gBooted = false;
bool  gWasPressingPunch = false;
void* gRodObj = nullptr;
void* gFishObj = nullptr;

struct FishEntry {
    const char* name;
    int minCash;
    int maxCash;
    float difficulty; // Higher = more taps needed to reel in
};

const FishEntry kFishPool[] = {
    { "Atlantic Sardine",      150,  280, 0.25f },
    { "Moroccan Sea Bass",     320,  580, 0.20f },
    { "Atlantic Mackerel",     450,  750, 0.18f },
    { "Casablanca Bluefin",    850, 1450, 0.14f },
    { "Golden Swordfish",     1500, 2400, 0.11f },
    { "Sunken Pirate Chest",  3000, 5000, 0.09f }
};
void ToU16(const char* src, uint16_t* dst, size_t maxLen) {
    size_t n = strlen(src);
    if (n > maxLen - 1) n = maxLen - 1;
    for (size_t i = 0; i != n; i++) dst[i] = (uint8_t)src[i];
    dst[n] = 0;
}

void ShowSubtitle(const char* text, uint32_t durationMs) {
    if (!AddMessageJumpQ) return;
    static uint16_t subBuf[160];
    ToU16(text, subBuf, 160);
    AddMessageJumpQ(subBuf, durationMs, 0, false);
}

void ShowHelp(const char* txt) {
    if (!SetHelpMsg) return;
    static uint16_t buf[160];
    ToU16(txt, buf, 160);
    SetHelpMsg(buf, true, false, false);
}

void DrawText(const char* text, float x, float y, float w, float h, uint32_t color) {
    if (!Font_PrintString) return;
    static uint16_t u16[160];
    ToU16(text, u16, 160);
    uint32_t shadow = 0xFF000000;
    if (Font_SetFontStyle) Font_SetFontStyle(1);
    if (Font_SetScale) Font_SetScale(w, h);
    if (Font_SetDropShadowPosition) Font_SetDropShadowPosition(1);
    if (Font_SetDropColor) Font_SetDropColor(&shadow);
    if (Font_SetColor) Font_SetColor(&color);
    Font_PrintString(x, y, u16);
}

void DrawFrontEnd_hook(void* self) {
    DrawFrontEnd_orig(self);
    DrawText("Zayd Fishing System v4.0  |  Zayd Corp", 45.0f, 30.0f, 0.55f, 1.15f, 0xFF33D6FF);
}

void CHud_Draw_hook() {
    CHud_Draw_orig();
    if (gState == ST_WAITING_BITE) {
        char info[96];
        snprintf(info, sizeof(info), "Zayd Fishing: Waiting for bite... [Streak: %dx]", gStreak);
        DrawText(info, 45.0f, 200.0f, 0.42f, 0.90f, 0xFFFFFFFF);
    } else if (gState == ST_REELING_MINIGAME) {
        int bars = (int)(gReelProgress * 10.0f);
        if (bars > 10) bars = 10;
        if (bars < 0) bars = 0;
        char meter[96];
        snprintf(meter, sizeof(meter), "TAP PUNCH TO REEL!  [%.*s%.*s] %d%%",
                 bars, "||||||||||", 10 - bars, "..........", bars * 10);
        DrawText(meter, 45.0f, 200.0f, 0.48f, 1.05f, 0xFF44FF44);
    }
}
void GetEntityPos(void* ent, float& x, float& y, float& z) {
    uintptr_t m = *(uintptr_t*)((uintptr_t)ent + 0x18);
    if (m != 0) {
        x = *(float*)(m + 0x30); y = *(float*)(m + 0x34); z = *(float*)(m + 0x38);
    } else {
        x = *(float*)((uintptr_t)ent + 0x4); y = *(float*)((uintptr_t)ent + 0x8); z = *(float*)((uintptr_t)ent + 0xC);
    }
}

void SetEntityPosRaw(void* ent, float x, float y, float z) {
    if (!ent) return;
    uintptr_t m = *(uintptr_t*)((uintptr_t)ent + 0x18);
    if (m != 0) {
        *(float*)(m + 0x30) = x; *(float*)(m + 0x34) = y; *(float*)(m + 0x38) = z;
    } else {
        *(float*)((uintptr_t)ent + 0x4) = x; *(float*)((uintptr_t)ent + 0x8) = y; *(float*)((uintptr_t)ent + 0xC) = z;
    }
}

void FreezePed(void* ped) {
    *(float*)((uintptr_t)ped + 0x54) = 0.0f;
    *(float*)((uintptr_t)ped + 0x58) = 0.0f;
    *(float*)((uintptr_t)ped + 0x5C) = 0.0f;
}

void SpawnProps() {
    if (!gRodObj && CreateObj && WorldAdd) {
        if (ReqModel && LoadModels) { ReqModel(338, 0); LoadModels(false); }
        gRodObj = CreateObj(338);
        if (gRodObj) WorldAdd(gRodObj);
    }
    if (!gFishObj && CreateObj && WorldAdd) {
        if (ReqModel && LoadModels) { ReqModel(1604, 0); LoadModels(false); }
        gFishObj = CreateObj(1604);
        if (gFishObj) WorldAdd(gFishObj);
    }
}

void RemoveFishProp() {
    if (gFishObj) {
        if (WorldRemove) WorldRemove(gFishObj);
        if (EntityDel) EntityDel(gFishObj);
        gFishObj = nullptr;
    }
}

void RemoveAllProps() {
    RemoveFishProp();
    if (gRodObj) {
        if (WorldRemove) WorldRemove(gRodObj);
        if (EntityDel) EntityDel(gRodObj);
        gRodObj = nullptr;
    }
}

void UpdateRodAndFish(void* ped, float px, float py, float pz, bool holdFishInHand) {
    float fx = 0.0f, fy = 1.0f;
    uintptr_t pm = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (pm != 0) { fx = *(float*)(pm + 0x10); fy = *(float*)(pm + 0x14); }

    if (gRodObj) {
        float rHand[3] = { px, py, pz + 0.25f };
        if (GetBonePos) GetBonePos(ped, rHand, 24, true);
        uintptr_t rm = *(uintptr_t*)((uintptr_t)gRodObj + 0x18);
        if (rm != 0) {
            *(float*)(rm + 0x30) = rHand[0] + fx * 0.55f;
            *(float*)(rm + 0x34) = rHand[1] + fy * 0.55f;
            *(float*)(rm + 0x38) = rHand[2] + 0.40f;
            *(float*)(rm + 0x20) = fx * 0.75f;
            *(float*)(rm + 0x24) = fy * 0.75f;
            *(float*)(rm + 0x28) = 0.65f;
        }
    }

    if (holdFishInHand && gFishObj) {
        float lHand[3] = { px, py, pz + 0.25f };
        if (GetBonePos) GetBonePos(ped, lHand, 34, true);
        gTossStartPos[0] = lHand[0] + fx * 0.25f;
        gTossStartPos[1] = lHand[1] + fy * 0.25f;
        gTossStartPos[2] = lHand[2] + 0.05f;
        gTossVel[0] = fx * 5.5f;
        gTossVel[1] = fy * 5.5f;
        gTossVel[2] = 3.2f;
        SetEntityPosRaw(gFishObj, gTossStartPos[0], gTossStartPos[1], gTossStartPos[2]);
    }
}

void SetZoomCam(void* ped, bool active, float px, float py, float pz) {
    void* cam = (void*)aml->GetSym(pGTASA, "TheCamera");
    if (!cam) return;
    if (!active) { if (CamRestore) CamRestore(cam); return; }
    float fx = 0.0f, fy = 1.0f;
    uintptr_t pm = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (pm != 0) { fx = *(float*)(pm + 0x10); fy = *(float*)(pm + 0x14); }
    float camPos[3] = { px + fx * 1.65f - fy * 0.65f, py + fy * 1.65f + fx * 0.65f, pz + 0.45f };
    float camUp[3] = { 0.0f, 0.0f, 1.0f };
    if (CamSetPos && CamTakeCtrl) { CamSetPos(cam, camPos, camUp); CamTakeCtrl(cam, ped, 15, 1, 1); }
}
bool CheckWater(float px, float py, float pz) {
    if (GetWaterLevel) {
        for (float dx = -7.0f; dx <= 7.0f; dx += 3.5f) {
            for (float dy = -7.0f; dy <= 7.0f; dy += 3.5f) {
                float wz = -100.0f;
                if (GetWaterLevel(px + dx, py + dy, pz + 2.0f, &wz, nullptr, nullptr)) {
                    if (pz <= wz + 2.2f && pz >= wz - 1.2f) return true;
                }
            }
        }
    }
    return (pz >= -0.8f && pz <= 2.0f);
}

bool CheckPunchTap(void* ped) {
    uint8_t flags = *(uint8_t*)((uintptr_t)ped + 0x46C);
    bool pressing = (flags & 0x10) != 0;
    bool tapped = (pressing && !gWasPressingPunch);
    gWasPressingPunch = pressing;
    return tapped;
}

void PlayerPed_ProcessControl_hook(void* self) {
    PlayerPed_ProcessControl_orig(self);

    void* player = FindPlayerPed ? FindPlayerPed(-1) : nullptr;
    if (player && self != player) return;

    if (!gBooted) {
        gBooted = true;
        ShowHelp("Zayd Fishing System v4.0 Loaded! Stand near water to start.");
    }

    float px = 0, py = 0, pz = 0;
    GetEntityPos(self, px, py, pz);
    bool atWater = CheckWater(px, py, pz);
    float dt = 0.016f;

    switch (gState) {
        case ST_IDLE:
            if (atWater) {
                gTimer += dt;
                if (gTimer >= 1.2f) {
                    gState = ST_CUTSCENE_HOLD;
                    gTimer = 0.0f;
                    FreezePed(self);
                    SpawnProps();
                    SetZoomCam(self, true, px, py, pz);
                    ShowSubtitle("Let's go fishing!", 3200);
                }
            } else {
                gTimer = 0.0f;
                gStreak = 0;
            }
            break;

        case ST_CUTSCENE_HOLD:
            gTimer += dt;
            FreezePed(self);
            UpdateRodAndFish(self, px, py, pz, true);
            SetZoomCam(self, true, px, py, pz);
            if (gTimer >= 2.2f) {
                gState = ST_CUTSCENE_TOSS;
                gTimer = 0.0f;
            }
            break;

        case ST_CUTSCENE_TOSS:
            gTimer += dt;
            FreezePed(self);
            UpdateRodAndFish(self, px, py, pz, false);
            if (gFishObj) {
                float tx = gTossStartPos[0] + gTossVel[0] * gTimer;
                float ty = gTossStartPos[1] + gTossVel[1] * gTimer;
                float tz = gTossStartPos[2] + (gTossVel[2] * gTimer) - (4.9f * gTimer * gTimer);
                SetEntityPosRaw(gFishObj, tx, ty, tz);
            }
            if (gTimer >= 1.0f) {
                RemoveFishProp();
                SetZoomCam(self, false, 0, 0, 0);
                gState = ST_WAITING_BITE;
                gTimer = 0.0f;
                gBiteTarget = 3.0f + (rand() % 4);
                ShowHelp("Controls unlocked! Wait for a bite, then tap Punch repeatedly!");
            }
            break;

        case ST_WAITING_BITE:
            UpdateRodAndFish(self, px, py, pz, false);
            if (!atWater) {
                RemoveAllProps();
                gState = ST_IDLE;
                gTimer = 0.0f;
                gStreak = 0;
                ShowHelp("Fishing stopped: Walked away from the shoreline.");
                break;
            }
            gTimer += dt;
            if (gTimer >= gBiteTarget) {
                gState = ST_REELING_MINIGAME;
                gTimer = 0.0f;
                gReelProgress = 0.30f;
                ShowHelp("~g~BITE! Tap the Punch button repeatedly to reel it in!");
            }
            break;

        case ST_REELING_MINIGAME: {
            UpdateRodAndFish(self, px, py, pz, false);
            int fishIdx = gTotalCaught % 6;
            const FishEntry& fish = kFishPool[fishIdx];

            if (CheckPunchTap(self)) {
                gReelProgress += fish.difficulty;
            } else {
                gReelProgress -= 0.09f * dt; // Fish pulls back slowly
            }

            if (gReelProgress >= 1.0f) {
                gTotalCaught++;
                gStreak++;
                int base = fish.minCash + (rand() % (fish.maxCash - fish.minCash + 1));
                int bonus = (gStreak > 1) ? (base * (gStreak - 1) / 4) : 0;
                int totalPay = base + bonus;

                uintptr_t wp = aml->GetSym(pGTASA, "_ZN6CWorld7PlayersE");
                if (wp) { *(int*)(wp + 0xB8) += totalPay; *(int*)(wp + 0xBC) += totalPay; }

                char msg[128];
                snprintf(msg, sizeof(msg), "Caught %s! +$%d (Streak: %dx)", fish.name, totalPay, gStreak);
                ShowHelp(msg);

                gState = ST_COOLDOWN;
                gTimer = 0.0f;
            } else if (gReelProgress <= 0.0f) {
                gStreak = 0;
                ShowHelp("~r~The fish broke free! Keep tapping Punch faster next time.");
                gState = ST_COOLDOWN;
                gTimer = 0.0f;
            }
            break;
        }

        case ST_COOLDOWN:
            UpdateRodAndFish(self, px, py, pz, false);
            if (!atWater) {
                RemoveAllProps();
                gState = ST_IDLE;
                gTimer = 0.0f;
                break;
            }
            gTimer += dt;
            if (gTimer >= 2.0f) {
                gState = ST_WAITING_BITE;
                gTimer = 0.0f;
                gBiteTarget = 3.0f + (rand() % 4);
                ShowHelp("Line cast again! Wait for the next bite...");
            }
            break;
    }
}

__attribute__((visibility("default"))) extern "C" void OnModLoad() {
    srand(time(nullptr));
    pGTASA = aml->GetLib("libGTASA.so");
    if (!pGTASA) return;

    *(void**)&FindPlayerPed            = (void*)aml->GetSym(pGTASA, "_Z13FindPlayerPedi");
    *(void**)&GetWaterLevel            = (void*)aml->GetSym(pGTASA, "_ZN11CWaterLevel22GetWaterLevelNoWavesEfffPfS0_S0_");
    *(void**)&SetHelpMsg               = (void*)aml->GetSym(pGTASA, "_ZN4CHud14SetHelpMessageEPKtbbb");
    *(void**)&AddMessageJumpQ          = (void*)aml->GetSym(pGTASA, "_ZN9CMessages15AddMessageJumpQEPtjtbb");
    *(void**)&Font_PrintString         = (void*)aml->GetSym(pGTASA, "_ZN5CFont11PrintStringEffPt");
    *(void**)&Font_SetScale            = (void*)aml->GetSym(pGTASA, "_ZN5CFont8SetScaleEff");
    *(void**)&Font_SetColor            = (void*)aml->GetSym(pGTASA, "_ZN5CFont8SetColorE5CRGBA");
    *(void**)&Font_SetDropShadowPosition = (void*)aml->GetSym(pGTASA, "_ZN5CFont21SetDropShadowPositionEs");
    *(void**)&Font_SetDropColor        = (void*)aml->GetSym(pGTASA, "_ZN5CFont12SetDropColorE5CRGBA");
    *(void**)&Font_SetFontStyle        = (void*)aml->GetSym(pGTASA, "_ZN5CFont12SetFontStyleEs");
    *(void**)&CreateObj                = (void*)aml->GetSym(pGTASA, "_ZN7CObject6CreateEi");
    *(void**)&WorldAdd                 = (void*)aml->GetSym(pGTASA, "_ZN6CWorld3AddEP7CEntity");
    *(void**)&WorldRemove              = (void*)aml->GetSym(pGTASA, "_ZN6CWorld6RemoveEP7CEntity");
    *(void**)&EntityDel                = (void*)aml->GetSym(pGTASA, "_ZN7CEntityD2Ev");
    *(void**)&GetBonePos               = (void*)aml->GetSym(pGTASA, "_ZN4CPed15GetBonePositionER7CVectorjb");
    *(void**)&ReqModel                 = (void*)aml->GetSym(pGTASA, "_ZN10CStreaming12RequestModelEii");
    *(void**)&LoadModels               = (void*)aml->GetSym(pGTASA, "_ZN10CStreaming22LoadAllRequestedModelsEb");
    *(void**)&CamTakeCtrl              = (void*)aml->GetSym(pGTASA, "_ZN7CCamera11TakeControlEP7CEntityssi");
    *(void**)&CamSetPos                = (void*)aml->GetSym(pGTASA, "_ZN7CCamera27SetCamPositionForFixedModeERK7CVectorS2_");
    *(void**)&CamRestore               = (void*)aml->GetSym(pGTASA, "_ZN7CCamera18RestoreWithJumpCutEv");

    uintptr_t menuDraw = aml->GetSym(pGTASA, "_ZN12CMenuManager12DrawFrontEndEv");
    if (menuDraw) aml->Hook((void*)menuDraw, (void*)DrawFrontEnd_hook, (void**)&DrawFrontEnd_orig);

    uintptr_t hudDraw = aml->GetSym(pGTASA, "_ZN4CHud4DrawEv");
    if (hudDraw) aml->Hook((void*)hudDraw, (void*)CHud_Draw_hook, (void**)&CHud_Draw_orig);

    uintptr_t pedProc = aml->GetSym(pGTASA, "_ZN10CPlayerPed14ProcessControlEv");
    if (pedProc) aml->Hook((void*)pedProc, (void*)PlayerPed_ProcessControl_hook, (void**)&PlayerPed_ProcessControl_orig);
}
