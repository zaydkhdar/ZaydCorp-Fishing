#include <mod/amlmod.h>
#include <mod/logger.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <cmath>

MYMOD(net.zaydcorp.gtasa.fishing, ZaydCorp Fishing, 3.0.0, Zayd Corp)

uintptr_t pGTASA = 0;
void  (*PlayerPed_ProcessControl_orig)(void* self);
void  (*DrawFrontEnd_orig)(void* self);
void* (*FindPlayerPed)(int) = nullptr;
bool  (*GetWaterLevel)(float, float, float, float*, float*, float*) = nullptr;
void  (*SetHelpMsg)(const uint16_t*, bool, bool, bool) = nullptr;
void  (*SetHelpMsgChar)(const char*, bool, bool, bool) = nullptr;
void  (*Font_PrintString)(float x, float y, const uint16_t* text) = nullptr;
void  (*Font_SetScale)(float w, float h) = nullptr;
void  (*Font_SetColor)(uint32_t* rgba) = nullptr;
void* (*CreateObj)(int) = nullptr;
void  (*WorldAdd)(void*) = nullptr;
void  (*WorldRemove)(void*) = nullptr;
void  (*EntityDel)(void*) = nullptr;
void  (*GetBonePos)(void*, float*, int, bool) = nullptr;
void* (*BlendAnim)(void*, int, int, float) = nullptr;
void  (*ReqModel)(int, int) = nullptr;
void  (*LoadModels)(bool) = nullptr;
void  (*CamTakeCtrl)(void*, void*, short, short, int) = nullptr;
void  (*CamSetPos)(void*, float*, float*) = nullptr;
void  (*CamRestore)(void*) = nullptr;

int state = 0, caught = 0;
float timer = 0.0f, biteTime = 0.0f;
bool booted = false;
void* rodObj = nullptr;

void ToU16(const char* src, uint16_t* dst, size_t maxLen) {
    size_t n = strlen(src);
    if (n > maxLen - 1) n = maxLen - 1;
    for (size_t i = 0; i != n; i++) dst[i] = (uint8_t)src[i];
    dst[n] = 0;
}

void DrawScreenBanner(const char* label, float x, float y) {
    if (!Font_PrintString) return;
    static uint16_t u16[128];
    ToU16(label, u16, 128);
    uint32_t gold = 0xFF33CCFF;
    if (Font_SetScale) Font_SetScale(0.55f, 1.1f);
    if (Font_SetColor) Font_SetColor(&gold);
    Font_PrintString(x, y, u16);
}

void DrawFrontEnd_hook(void* self) {
    DrawFrontEnd_orig(self);
    DrawScreenBanner("Zayd Fishing System - Zayd Corp", 40.0f, 35.0f);
}

void Msg(const char* txt) {
    logger->Info("%s", txt);
    if (SetHelpMsg) {
        static uint16_t buf[128];
        ToU16(txt, buf, 128);
        SetHelpMsg(buf, true, false, false);
    } else if (SetHelpMsgChar) {
        SetHelpMsgChar(txt, true, false, false);
    }
}

void GetPos(void* ent, float& x, float& y, float& z) {
    uintptr_t m = *(uintptr_t*)((uintptr_t)ent + 0x18);
    if (m != 0) {
        x = *(float*)(m + 0x30); y = *(float*)(m + 0x34); z = *(float*)(m + 0x38);
    } else {
        x = *(float*)((uintptr_t)ent + 0x4); y = *(float*)((uintptr_t)ent + 0x8); z = *(float*)((uintptr_t)ent + 0xC);
    }
}

void UpdateRod(void* ped, float px, float py, float pz) {
    if (!rodObj) return;
    float h[3] = { px, py, pz + 0.2f };
    if (GetBonePos) GetBonePos(ped, h, 24, true);
    float fx = 0.0f, fy = 1.0f;
    uintptr_t pm = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (pm != 0) { fx = *(float*)(pm + 0x10); fy = *(float*)(pm + 0x14); }
    uintptr_t rm = *(uintptr_t*)((uintptr_t)rodObj + 0x18);
    if (rm != 0) {
        *(float*)(rm + 0x30) = h[0] + fx * 0.45f;
        *(float*)(rm + 0x34) = h[1] + fy * 0.45f;
        *(float*)(rm + 0x38) = h[2] + 0.35f;
        *(float*)(rm + 0x20) = fx * 0.7f;
        *(float*)(rm + 0x24) = fy * 0.7f;
        *(float*)(rm + 0x28) = 0.7f;
    }
}
void PlayAnim(void* ped, int grp, int id) {
    if (!BlendAnim) return;
    void* clump = *(void**)((uintptr_t)ped + 0x20);
    if (clump) BlendAnim(clump, grp, id, 4.0f);
}

void ToggleCutscene(void* ped, bool enable, float px, float py, float pz) {
    void* cam = (void*)aml->GetSym(pGTASA, "TheCamera");
    if (!cam) return;
    if (!enable) { if (CamRestore) CamRestore(cam); return; }
    float fx = 0.0f, fy = 1.0f;
    uintptr_t pm = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (pm != 0) { fx = *(float*)(pm + 0x10); fy = *(float*)(pm + 0x14); }
    float pos[3] = { px + fx * 2.2f - fy * 3.0f, py + fy * 2.2f + fx * 3.0f, pz + 0.9f };
    float up[3] = { 0.0f, 0.0f, 1.0f };
    if (CamSetPos && CamTakeCtrl) { CamSetPos(cam, pos, up); CamTakeCtrl(cam, ped, 15, 1, 1); }
}

bool NearWater(float px, float py, float pz) {
    if (GetWaterLevel) {
        for (float dx = -8.0f; dx <= 8.0f; dx += 4.0f)
            for (float dy = -8.0f; dy <= 8.0f; dy += 4.0f) {
                float wz = -100.0f;
                if (GetWaterLevel(px + dx, py + dy, pz + 2.0f, &wz, nullptr, nullptr))
                    if (pz <= wz + 2.5f && pz >= wz - 1.5f) return true;
            }
    }
    return (pz >= -1.0f && pz <= 2.2f);
}

void PlayerPed_ProcessControl_hook(void* self) {
    PlayerPed_ProcessControl_orig(self);

    void* player = FindPlayerPed ? FindPlayerPed(-1) : nullptr;
    if (player && self != player) return;

    if (!booted) {
        booted = true;
        Msg("Zayd Fishing System Active! Walk to water.");
    }

    float px = 0, py = 0, pz = 0;
    GetPos(self, px, py, pz);
    if (rodObj) UpdateRod(self, px, py, pz);
    bool water = NearWater(px, py, pz);
    float dt = 0.016f;

    if (state == 0) {
        timer = water ? (timer + dt) : 0.0f;
        if (timer >= 1.5f) {
            state = 1; timer = 0.0f;
            if (ReqModel && LoadModels) { ReqModel(338, 0); LoadModels(false); }
            if (CreateObj && WorldAdd) { rodObj = CreateObj(338); if (rodObj) WorldAdd(rodObj); }
            PlayAnim(self, 0, 56);
            ToggleCutscene(self, true, px, py, pz);
            Msg("Zayd Fishing System: Casting line...");
        }
    } else if (state == 1) {
        timer += dt;
        if (timer >= 2.5f) {
            ToggleCutscene(self, false, 0, 0, 0);
            PlayAnim(self, 0, 0);
            state = 2; timer = 0.0f; biteTime = 3.0f + (rand() % 4);
            Msg("Waiting for a bite...");
        }
    } else if (state == 2) {
        if (!water) {
            if (rodObj) { WorldRemove(rodObj); EntityDel(rodObj); rodObj = nullptr; }
            state = 0; timer = 0.0f; Msg("Fishing cancelled."); return;
        }
        timer += dt;
        if (timer >= biteTime) {
            state = 3; timer = 0.0f; PlayAnim(self, 0, 56);
            Msg("~g~FISH ON THE HOOK! Reeling in...");
        }
    } else if (state == 3) {
        timer += dt;
        if (timer >= 1.5f) {
            caught++;
            int cash = 150 + (rand() % 350);
            uintptr_t wp = aml->GetSym(pGTASA, "_ZN6CWorld7PlayersE");
            if (wp) { *(int*)(wp + 0xB8) += cash; *(int*)(wp + 0xBC) += cash; }
            if (rodObj) { WorldRemove(rodObj); EntityDel(rodObj); rodObj = nullptr; }
            PlayAnim(self, 0, 0);
            char m[96]; snprintf(m, sizeof(m), "Caught a fish! +$%d (Total: %d)", cash, caught);
            Msg(m);
            state = 0; timer = -3.0f;
        }
    }
}

extern "C" void OnModLoad() {
    srand(time(nullptr));
    logger->SetTag("ZaydCorpFishing");
    logger->Info("Zayd Fishing System v3.0 initializing...");

    pGTASA = aml->GetLib("libGTASA.so");
    if (!pGTASA) return;

    *(void**)&FindPlayerPed    = (void*)aml->GetSym(pGTASA, "_Z13FindPlayerPedi");
    *(void**)&GetWaterLevel    = (void*)aml->GetSym(pGTASA, "_ZN11CWaterLevel22GetWaterLevelNoWavesEfffPfS0_S0_");
    *(void**)&SetHelpMsg       = (void*)aml->GetSym(pGTASA, "_ZN4CHud14SetHelpMessageEPKtbbb");
    *(void**)&SetHelpMsgChar   = (void*)aml->GetSym(pGTASA, "_ZN4CHud14SetHelpMessageEPKcbbb");
    *(void**)&Font_PrintString = (void*)aml->GetSym(pGTASA, "_ZN5CFont11PrintStringEffPt");
    *(void**)&Font_SetScale    = (void*)aml->GetSym(pGTASA, "_ZN5CFont8SetScaleEff");
    *(void**)&Font_SetColor    = (void*)aml->GetSym(pGTASA, "_ZN5CFont8SetColorE5CRGBA");
    *(void**)&CreateObj        = (void*)aml->GetSym(pGTASA, "_ZN7CObject6CreateEi");
    *(void**)&WorldAdd         = (void*)aml->GetSym(pGTASA, "_ZN6CWorld3AddEP7CEntity");
    *(void**)&WorldRemove      = (void*)aml->GetSym(pGTASA, "_ZN6CWorld6RemoveEP7CEntity");
    *(void**)&EntityDel        = (void*)aml->GetSym(pGTASA, "_ZN7CEntityD2Ev");
    *(void**)&GetBonePos       = (void*)aml->GetSym(pGTASA, "_ZN4CPed15GetBonePositionER7CVectorjb");
    *(void**)&BlendAnim        = (void*)aml->GetSym(pGTASA, "_ZN12CAnimManager14BlendAnimationEP7RpClump12AssocGroupId11AnimationIdf");
    *(void**)&ReqModel         = (void*)aml->GetSym(pGTASA, "_ZN10CStreaming12RequestModelEii");
    *(void**)&LoadModels       = (void*)aml->GetSym(pGTASA, "_ZN10CStreaming22LoadAllRequestedModelsEb");
    *(void**)&CamTakeCtrl      = (void*)aml->GetSym(pGTASA, "_ZN7CCamera11TakeControlEP7CEntityssi");
    *(void**)&CamSetPos        = (void*)aml->GetSym(pGTASA, "_ZN7CCamera27SetCamPositionForFixedModeERK7CVectorS2_");
    *(void**)&CamRestore       = (void*)aml->GetSym(pGTASA, "_ZN7CCamera18RestoreWithJumpCutEv");

    uintptr_t menuDraw = aml->GetSym(pGTASA, "_ZN12CMenuManager12DrawFrontEndEv");
    if (menuDraw) aml->Hook((void*)menuDraw, (void*)DrawFrontEnd_hook, (void**)&DrawFrontEnd_orig);

    uintptr_t pedProc = aml->GetSym(pGTASA, "_ZN10CPlayerPed14ProcessControlEv");
    if (pedProc) aml->Hook((void*)pedProc, (void*)PlayerPed_ProcessControl_hook, (void**)&PlayerPed_ProcessControl_orig);
}
