#include <mod/amlmod.h>
#include <mod/logger.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <cmath>

MYMOD(net.zaydcorp.gtasa.fishing, ZaydCorp Fishing, 3.1.0, Zayd Corp)

// Core Engine Pointers
uintptr_t pGTASA = 0;
void  (*PlayerPed_ProcessControl_orig)(void* self);
void  (*DrawFrontEnd_orig)(void* self);
void  (*CHud_Draw_orig)();

void* (*FindPlayerPed)(int) = nullptr;
bool  (*GetWaterLevel)(float, float, float, float*, float*, float*) = nullptr;
void  (*SetHelpMsg)(const uint16_t*, bool, bool, bool) = nullptr;
void  (*SetHelpMsgChar)(const char*, bool, bool, bool) = nullptr;

// Font & Screen Rendering
void  (*Font_PrintString)(float x, float y, const uint16_t* text) = nullptr;
void  (*Font_SetScale)(float w, float h) = nullptr;
void  (*Font_SetColor)(uint32_t* rgba) = nullptr;
void  (*Font_SetDropShadowPosition)(short pos) = nullptr;
void  (*Font_SetDropColor)(uint32_t* rgba) = nullptr;
void  (*Font_SetFontStyle)(short style) = nullptr;

// Object, Streaming, Bone & Animation Functions
void* (*CreateObj)(int) = nullptr;
void  (*WorldAdd)(void*) = nullptr;
void  (*WorldRemove)(void*) = nullptr;
void  (*EntityDel)(void*) = nullptr;
void  (*GetBonePos)(void*, float*, int, bool) = nullptr;
void* (*BlendAnim)(void*, int, int, float) = nullptr;
void  (*ReqModel)(int, int) = nullptr;
void  (*LoadModels)(bool) = nullptr;

// Cutscene Camera Functions
void  (*CamTakeCtrl)(void*, void*, short, short, int) = nullptr;
void  (*CamSetPos)(void*, float*, float*) = nullptr;
void  (*CamRestore)(void*) = nullptr;

// Fishing State Machine
enum FishState {
    ST_IDLE = 0,
    ST_CUTSCENE_CAST,
    ST_WAITING,
    ST_BITE_REELING,
    ST_COOLDOWN
};

FishState gState = ST_IDLE;
float gTimer = 0.0f;
float gBiteTarget = 0.0f;
int   gTotalCaught = 0;
int   gTotalEarned = 0;
bool  gBooted = false;
void* gRodObj = nullptr;
char  gLastCatchBanner[96] = "Zayd Fishing System Ready";

struct FishType {
    const char* name;
    int minCash;
    int maxCash;
};

const FishType kFishTable[] = {
    { "Atlantic Sardine",    120,  220 },
    { "Moroccan Sea Bass",   250,  450 },
    { "Bluefin Tuna",        500,  850 },
    { "Golden Dorado",       900, 1400 },
    { "Sunken Treasure Box", 1800, 3000 }
};

void ToU16(const char* src, uint16_t* dst, size_t maxLen) {
    size_t n = strlen(src);
    if (n > maxLen - 1) n = maxLen - 1;
    for (size_t i = 0; i != n; i++) dst[i] = (uint8_t)src[i];
    dst[n] = 0;
}

void RenderTextOnScreen(const char* text, float x, float y, float scaleW, float scaleH, uint32_t color) {
    if (!Font_PrintString) return;
    static uint16_t u16[160];
    ToU16(text, u16, 160);
    uint32_t shadow = 0xFF000000;
    if (Font_SetFontStyle) Font_SetFontStyle(1);
    if (Font_SetScale) Font_SetScale(scaleW, scaleH);
    if (Font_SetDropShadowPosition) Font_SetDropShadowPosition(1);
    if (Font_SetDropColor) Font_SetDropColor(&shadow);
    if (Font_SetColor) Font_SetColor(&color);
    Font_PrintString(x, y, u16);
}

void ShowHelp(const char* txt) {
    if (logger) logger->Info("%s", txt);
    if (SetHelpMsg) {
        static uint16_t buf[160];
        ToU16(txt, buf, 160);
        SetHelpMsg(buf, true, false, false);
    } else if (SetHelpMsgChar) {
        SetHelpMsgChar(txt, true, false, false);
    }
}

void DrawFrontEnd_hook(void* self) {
    DrawFrontEnd_orig(self);
    RenderTextOnScreen("Zayd Fishing System v3.1  |  Zayd Corp", 45.0f, 30.0f, 0.55f, 1.15f, 0xFF33D6FF);
}

void CHud_Draw_hook() {
    CHud_Draw_orig();
    if (gState != ST_IDLE && gState != ST_COOLDOWN) {
        RenderTextOnScreen("Zayd Fishing System [ACTIVE]", 45.0f, 220.0f, 0.45f, 0.95f, 0xFF55FF55);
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

void SpawnAndAttachRod(void* ped, float px, float py, float pz) {
    if (!gRodObj) {
        if (ReqModel && LoadModels) {
            ReqModel(338, 0);
            LoadModels(false);
        }
        if (CreateObj && WorldAdd) {
            gRodObj = CreateObj(338);
            if (gRodObj) WorldAdd(gRodObj);
        }
    }
    if (!gRodObj) return;

    float hand[3] = { px, py, pz + 0.25f };
    if (GetBonePos) GetBonePos(ped, hand, 24, true);

    float fx = 0.0f, fy = 1.0f;
    uintptr_t pm = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (pm != 0) {
        fx = *(float*)(pm + 0x10);
        fy = *(float*)(pm + 0x14);
    }

    uintptr_t rm = *(uintptr_t*)((uintptr_t)gRodObj + 0x18);
    if (rm != 0) {
        *(float*)(rm + 0x30) = hand[0] + fx * 0.50f;
        *(float*)(rm + 0x34) = hand[1] + fy * 0.50f;
        *(float*)(rm + 0x38) = hand[2] + 0.38f;
        *(float*)(rm + 0x20) = fx * 0.72f;
        *(float*)(rm + 0x24) = fy * 0.72f;
        *(float*)(rm + 0x28) = 0.68f;
    }
}

void DestroyRod() {
    if (!gRodObj) return;
    if (WorldRemove) WorldRemove(gRodObj);
    if (EntityDel) EntityDel(gRodObj);
    gRodObj = nullptr;
}

void PlayPedAnim(void* ped, int grp, int id) {
    if (!BlendAnim) return;
    void* clump = *(void**)((uintptr_t)ped + 0x20);
    if (clump) BlendAnim(clump, grp, id, 4.0f);
}

void SetCutsceneCam(void* ped, bool active, float px, float py, float pz, float progress) {
    void* cam = (void*)aml->GetSym(pGTASA, "TheCamera");
    if (!cam) return;
    if (!active) {
        if (CamRestore) CamRestore(cam);
        return;
    }
    float fx = 0.0f, fy = 1.0f;
    uintptr_t pm = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (pm != 0) {
        fx = *(float*)(pm + 0x10);
        fy = *(float*)(pm + 0x14);
    }
    // Smooth side-to-front panning shot during the 3-second cast cutscene
    float pan = sinf(progress * 1.57f) * 1.2f;
    float camPos[3] = {
        px + fx * (2.4f + pan) - fy * 3.1f,
        py + fy * (2.4f + pan) + fx * 3.1f,
        pz + 0.85f + (progress * 0.25f)
    };
    float camUp[3] = { 0.0f, 0.0f, 1.0f };
    if (CamSetPos && CamTakeCtrl) {
        CamSetPos(cam, camPos, camUp);
        CamTakeCtrl(cam, ped, 15, 1, 1);
    }
}

bool CheckWaterNearby(float px, float py, float pz) {
    if (GetWaterLevel) {
        for (float dx = -8.0f; dx <= 8.0f; dx += 4.0f) {
            for (float dy = -8.0f; dy <= 8.0f; dy += 4.0f) {
                float wz = -100.0f;
                if (GetWaterLevel(px + dx, py + dy, pz + 2.0f, &wz, nullptr, nullptr)) {
                    if (pz <= wz + 2.5f && pz >= wz - 1.5f) return true;
                }
            }
        }
    }
    return (pz >= -1.0f && pz <= 2.2f);
}

void PlayerPed_ProcessControl_hook(void* self) {
    PlayerPed_ProcessControl_orig(self);

    void* player = FindPlayerPed ? FindPlayerPed(-1) : nullptr;
    if (player && self != player) return;

    if (!gBooted) {
        gBooted = true;
        ShowHelp("Zayd Fishing System v3.1 Loaded! Stand near water to cast.");
    }

    float px = 0, py = 0, pz = 0;
    GetEntityPos(self, px, py, pz);
    if (gRodObj) SpawnAndAttachRod(self, px, py, pz);

    bool atWater = CheckWaterNearby(px, py, pz);
    float dt = 0.016f;

    switch (gState) {
        case ST_IDLE:
            if (atWater) {
                gTimer += dt;
                if (gTimer >= 1.5f) {
                    gState = ST_CUTSCENE_CAST;
                    gTimer = 0.0f;
                    SpawnAndAttachRod(self, px, py, pz);
                    PlayPedAnim(self, 0, 56);
                    SetCutsceneCam(self, true, px, py, pz, 0.0f);
                    ShowHelp("Zayd Fishing System: Casting line into the water...");
                }
            } else {
                gTimer = 0.0f;
            }
            break;

        case ST_CUTSCENE_CAST:
            gTimer += dt;
            SetCutsceneCam(self, true, px, py, pz, gTimer / 3.0f);
            if (gTimer >= 3.0f) {
                SetCutsceneCam(self, false, 0, 0, 0, 0.0f);
                PlayPedAnim(self, 0, 0);
                gState = ST_WAITING;
                gTimer = 0.0f;
                gBiteTarget = 3.0f + (rand() % 5);
                ShowHelp("Line cast! Stay at the shore and wait for a bite...");
            }
            break;

        case ST_WAITING:
            if (!atWater) {
                DestroyRod();
                SetCutsceneCam(self, false, 0, 0, 0, 0.0f);
                gState = ST_IDLE;
                gTimer = 0.0f;
                ShowHelp("Fishing cancelled: You walked away from the water.");
                break;
            }
            gTimer += dt;
            if (gTimer >= gBiteTarget) {
                gState = ST_BITE_REELING;
                gTimer = 0.0f;
                PlayPedAnim(self, 0, 56);
                ShowHelp("~g~BITE DETECTED! Reeling in the catch...");
            }
            break;

        case ST_BITE_REELING:
            gTimer += dt;
            if (gTimer >= 1.8f) {
                int idx = rand() % 5;
                const FishType& fish = kFishTable[idx];
                int reward = fish.minCash + (rand() % (fish.maxCash - fish.minCash + 1));

                gTotalCaught++;
                gTotalEarned += reward;

                uintptr_t wp = aml->GetSym(pGTASA, "_ZN6CWorld7PlayersE");
                if (wp) {
                    *(int*)(wp + 0xB8) += reward;
                    *(int*)(wp + 0xBC) += reward;
                }

                DestroyRod();
                PlayPedAnim(self, 0, 0);

                snprintf(gLastCatchBanner, sizeof(gLastCatchBanner),
                         "Caught %s! +$%d  (Total Caught: %d)", fish.name, reward, gTotalCaught);
                ShowHelp(gLastCatchBanner);

                gState = ST_COOLDOWN;
                gTimer = 0.0f;
            }
            break;

        case ST_COOLDOWN:
            gTimer += dt;
            if (gTimer >= 3.0f) {
                gState = ST_IDLE;
                gTimer = 0.0f;
            }
            break;
    }
}

__attribute__((visibility("default"))) extern "C" void OnModLoad() {
    srand(time(nullptr));
    if (logger) {
        logger->SetTag("ZaydCorpFishing");
        logger->Info("Zayd Fishing System v3.1 loaded!");
    }

    pGTASA = aml->GetLib("libGTASA.so");
    if (!pGTASA) return;

    *(void**)&FindPlayerPed            = (void*)aml->GetSym(pGTASA, "_Z13FindPlayerPedi");
    *(void**)&GetWaterLevel            = (void*)aml->GetSym(pGTASA, "_ZN11CWaterLevel22GetWaterLevelNoWavesEfffPfS0_S0_");
    *(void**)&SetHelpMsg               = (void*)aml->GetSym(pGTASA, "_ZN4CHud14SetHelpMessageEPKtbbb");
    *(void**)&SetHelpMsgChar           = (void*)aml->GetSym(pGTASA, "_ZN4CHud14SetHelpMessageEPKcbbb");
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
    *(void**)&BlendAnim                = (void*)aml->GetSym(pGTASA, "_ZN12CAnimManager14BlendAnimationEP7RpClump12AssocGroupId11AnimationIdf");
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
