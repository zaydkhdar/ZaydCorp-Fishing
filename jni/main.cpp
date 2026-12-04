#include <mod/amlmod.h>
#include <mod/logger.h>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <cstring>

MYMOD(net.zaydcorp.gtasa.fishing, ZaydCorp Fishing, 2.0.0, Zayd Corp)

uintptr_t pGTASA = 0;

// Core Game Hooks & Functions
void  (*CGame_Process_orig)();
void* (*FindPlayerPed)(int playerId) = nullptr;
bool  (*CWaterLevel_GetWaterLevelNoWaves)(float x, float y, float z, float* pWaterZ, float* arg5, float* arg6) = nullptr;
void  (*CHud_SetHelpMessage)(const uint16_t* text, bool quickMessage, bool permanent, bool addToBrief) = nullptr;
void  (*CHud_SetHelpMessageChar)(const char* text, bool quickMessage, bool permanent, bool addToBrief) = nullptr;

// Object, Bone & Animation Functions
void* (*CObject_Create)(int modelId) = nullptr;
void  (*CWorld_Add)(void* entity) = nullptr;
void  (*CWorld_Remove)(void* entity) = nullptr;
void  (*CEntity_Delete)(void* entity) = nullptr;
void  (*CPed_GetBonePosition)(void* ped, float* outVec, int boneId, bool updateSkinBones) = nullptr;
void* (*CAnimManager_BlendAnimation)(void* clump, int animGroup, int animId, float blendDelta) = nullptr;
void  (*CStreaming_RequestModel)(int modelId, int flags) = nullptr;
void  (*CStreaming_LoadAllRequestedModels)(bool onlyPriority) = nullptr;

// Cutscene Camera Functions
void  (*CCamera_TakeControl)(void* camera, void* targetEntity, short mode, short switchStyle, int whoIsTakingControl) = nullptr;
void  (*CCamera_SetCamPositionForFixedMode)(void* camera, float* camPos, float* camUp) = nullptr;
void  (*CCamera_RestoreWithJumpCut)(void* camera) = nullptr;

// Fishing State Machine
enum FishingState {
    STATE_IDLE = 0,
    STATE_CUTSCENE_CAST,
    STATE_WAITING_FOR_BITE,
    STATE_BITE_ACTIVE
};

FishingState currentState = STATE_IDLE;
float stateTimer = 0.0f;
float targetBiteTime = 0.0f;
int fishCaughtCount = 0;
bool bootMsgShown = false;

void* fishingRodObj = nullptr;
const int MODEL_FISHING_ROD = 338; // Pool cue model repurposed as fishing rod
const int BONE_RIGHT_HAND = 24;

// Convert ASCII to UTF-16 for GTA SA 2.10 Android HUD
// Convert ASCII to UTF-16 for GTA SA 2.10 Android HUD
void ShowMsg(const char* text) {
    logger->Info("%s", text);
    if (CHud_SetHelpMessage) {
        static uint16_t u16Buf[256];
        size_t len = strlen(text);
        if (len > 250) len = 250;
        for (size_t i = 0; i != len; i++) {
            u16Buf[i] = (uint16_t)(unsigned char)text[i];
        }
        u16Buf[len] = 0;
        CHud_SetHelpMessage(u16Buf, true, false, false);
    } else if (CHud_SetHelpMessageChar) {
        CHud_SetHelpMessageChar(text, true, false, false);
    }
}

void GetEntityPos(void* entity, float& outX, float& outY, float& outZ) {
    if (!entity) return;
    uintptr_t matrixPtr = *(uintptr_t*)((uintptr_t)entity + 0x18);
    if (matrixPtr != 0) {
        outX = *(float*)(matrixPtr + 0x30);
        outY = *(float*)(matrixPtr + 0x34);
        outZ = *(float*)(matrixPtr + 0x38);
    } else {
        outX = *(float*)((uintptr_t)entity + 0x4);
        outY = *(float*)((uintptr_t)entity + 0x8);
        outZ = *(float*)((uintptr_t)entity + 0xC);
    }
}

void SetEntityPosAndTilt(void* entity, float x, float y, float z, float forwardX, float forwardY) {
    if (!entity) return;
    uintptr_t matrixPtr = *(uintptr_t*)((uintptr_t)entity + 0x18);
    if (matrixPtr > 0x10000) {
        *(float*)(matrixPtr + 0x30) = x;
        *(float*)(matrixPtr + 0x34) = y;
        *(float*)(matrixPtr + 0x38) = z;
        *(float*)(matrixPtr + 0x20) = forwardX * 0.7f;
        *(float*)(matrixPtr + 0x24) = forwardY * 0.7f;
        *(float*)(matrixPtr + 0x28) = 0.7f;
    } else {
        *(float*)((uintptr_t)entity + 0x4) = x;
        *(float*)((uintptr_t)entity + 0x8) = y;
        *(float*)((uintptr_t)entity + 0xC) = z;
    }
}

void SpawnFishingRod(float x, float y, float z) {
    if (fishingRodObj) return;
    if (CStreaming_RequestModel && CStreaming_LoadAllRequestedModels) {
        CStreaming_RequestModel(MODEL_FISHING_ROD, 0);
        CStreaming_LoadAllRequestedModels(false);
    }
    if (CObject_Create && CWorld_Add) {
        fishingRodObj = CObject_Create(MODEL_FISHING_ROD);
        if (fishingRodObj) {
            SetEntityPosAndTilt(fishingRodObj, x, y, z, 0.0f, 1.0f);
            CWorld_Add(fishingRodObj);
        }
    }
}

void RemoveFishingRod() {
    if (!fishingRodObj) return;
    if (CWorld_Remove) CWorld_Remove(fishingRodObj);
    if (CEntity_Delete) CEntity_Delete(fishingRodObj);
    fishingRodObj = nullptr;
}
void UpdateFishingRodInHand(void* ped, float px, float py, float pz) {
    if (!fishingRodObj || !ped) return;

    float handPos[3] = { px, py, pz + 0.2f };
    if (CPed_GetBonePosition) {
        CPed_GetBonePosition(ped, handPos, BONE_RIGHT_HAND, true);
    }

    float fwdX = 0.0f, fwdY = 1.0f;
    uintptr_t matrixPtr = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (matrixPtr > 0x10000) {
        fwdX = *(float*)(matrixPtr + 0x10);
        fwdY = *(float*)(matrixPtr + 0x14);
    }

    SetEntityPosAndTilt(
        fishingRodObj,
        handPos[0] + fwdX * 0.45f,
        handPos[1] + fwdY * 0.45f,
        handPos[2] + 0.35f,
        fwdX,
        fwdY
    );
}

void PlayFishingAnimation(void* ped, int animGroup, int animId) {
    if (!ped || !CAnimManager_BlendAnimation) return;
    void* rwClump = *(void**)((uintptr_t)ped + 0x20);
    if (rwClump) {
        CAnimManager_BlendAnimation(rwClump, animGroup, animId, 4.0f);
    }
}

void TriggerFishingCutscene(void* ped, float px, float py, float pz) {
    void* theCamera = (void*)aml->GetSym(pGTASA, "TheCamera");
    if (!theCamera || !ped) return;

    float fwdX = 0.0f, fwdY = 1.0f;
    uintptr_t matrixPtr = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (matrixPtr > 0x10000) {
        fwdX = *(float*)(matrixPtr + 0x10);
        fwdY = *(float*)(matrixPtr + 0x14);
    }

    float camPos[3] = {
        px + (fwdX * 2.2f) - (fwdY * 3.0f),
        py + (fwdY * 2.2f) + (fwdX * 3.0f),
        pz + 0.9f
    };
    float camUp[3] = { 0.0f, 0.0f, 1.0f };

    if (CCamera_SetCamPositionForFixedMode && CCamera_TakeControl) {
        CCamera_SetCamPositionForFixedMode(theCamera, camPos, camUp);
        CCamera_TakeControl(theCamera, ped, 15, 1, 1);
    }
}

void EndFishingCutscene() {
    void* theCamera = (void*)aml->GetSym(pGTASA, "TheCamera");
    if (theCamera && CCamera_RestoreWithJumpCut) {
        CCamera_RestoreWithJumpCut(theCamera);
    }
}

void AddPlayerCash(int amount) {
    uintptr_t worldPlayers = aml->GetSym(pGTASA, "_ZN6CWorld7PlayersE");
    if (worldPlayers) {
        int* pMoney = (int*)(worldPlayers + 0xB8);
        int* pDisplayMoney = (int*)(worldPlayers + 0xBC);
        *pMoney += amount;
        *pDisplayMoney += amount;
    }
}

bool IsNearWater(float px, float py, float pz) {
    if (CWaterLevel_GetWaterLevelNoWaves) {
        for (float dx = -8.0f; dx <= 8.0f; dx += 4.0f) {
            for (float dy = -8.0f; dy <= 8.0f; dy += 4.0f) {
                float waterZ = -100.0f;
                if (CWaterLevel_GetWaterLevelNoWaves(px + dx, py + dy, pz + 2.0f, &waterZ, nullptr, nullptr)) {
                    if (pz <= waterZ + 2.5f && pz >= waterZ - 1.5f) {
                        return true;
                    }
                }
            }
        }
    }
    if (pz >= -0.5f && pz <= 1.8f) {
        return true;
    }
    return false;
}

void CGame_Process_hook() {
    CGame_Process_orig();

    if (!FindPlayerPed) return;
    void* playerPed = FindPlayerPed(-1);
    if (!playerPed) return;

    if (!bootMsgShown) {
        bootMsgShown = true;
        ShowMsg("ZaydCorp Fishing v2.0 Loaded! Stand at the water edge.");
    }

    float px = 0, py = 0, pz = 0;
    GetEntityPos(playerPed, px, py, pz);

    if (fishingRodObj) {
        UpdateFishingRodInHand(playerPed, px, py, pz);
    }

    bool nearWater = IsNearWater(px, py, pz);
    float dt = 0.016f;

    switch (currentState) {
        case STATE_IDLE:
            if (nearWater) {
                stateTimer += dt;
                if (stateTimer >= 1.5f) {
                    currentState = STATE_CUTSCENE_CAST;
                    stateTimer = 0.0f;

                    SpawnFishingRod(px, py, pz);
                    PlayFishingAnimation(playerPed, 0, 56);
                    TriggerFishingCutscene(playerPed, px, py, pz);

                    ShowMsg("Zayd Corp Fishing: Casting line...");
                }
            } else {
                stateTimer = 0.0f;
            }
            break;

        case STATE_CUTSCENE_CAST:
            stateTimer += dt;
            if (stateTimer >= 2.5f) {
                EndFishingCutscene();
                PlayFishingAnimation(playerPed, 0, 0);
                currentState = STATE_WAITING_FOR_BITE;
                stateTimer = 0.0f;
                targetBiteTime = 3.0f + (rand() % 4);
                ShowMsg("Line in the water! Waiting for a bite...");
            }
            break;

        case STATE_WAITING_FOR_BITE:
            if (!nearWater) {
                RemoveFishingRod();
                EndFishingCutscene();
                currentState = STATE_IDLE;
                stateTimer = 0.0f;
                ShowMsg("Fishing cancelled: Moved away from the shoreline.");
                break;
            }
            stateTimer += dt;
            if (stateTimer >= targetBiteTime) {
                currentState = STATE_BITE_ACTIVE;
                stateTimer = 0.0f;
                PlayFishingAnimation(playerPed, 0, 56);
                ShowMsg("~g~FISH ON THE HOOK! Reeling it in...");
            }
            break;

        case STATE_BITE_ACTIVE:
            stateTimer += dt;
            if (stateTimer >= 1.5f) {
                fishCaughtCount++;
                int reward = 150 + (rand() % 350);
                AddPlayerCash(reward);

                RemoveFishingRod();
                PlayFishingAnimation(playerPed, 0, 0);

                char msg[128];
                snprintf(msg, sizeof(msg), "Caught a fish! +$%d (Total caught: %d)", reward, fishCaughtCount);
                ShowMsg(msg);

                currentState = STATE_IDLE;
                stateTimer = -3.0f;
            }
            break;
    }
}

extern "C" void OnModLoad() {
    srand(time(nullptr));
    logger->SetTag("ZaydCorpFishing");

    pGTASA = aml->GetLib("libGTASA.so");
    if (!pGTASA) return;

    *(void**)&FindPlayerPed = (void*)aml->GetSym(pGTASA, "_Z13FindPlayerPedi");
    *(void**)&CWaterLevel_GetWaterLevelNoWaves = (void*)aml->GetSym(pGTASA, "_ZN11CWaterLevel22GetWaterLevelNoWavesEfffPfS0_S0_");
    *(void**)&CHud_SetHelpMessage = (void*)aml->GetSym(pGTASA, "_ZN4CHud14SetHelpMessageEPKtbbb");
    *(void**)&CHud_SetHelpMessageChar = (void*)aml->GetSym(pGTASA, "_ZN4CHud14SetHelpMessageEPKcbbb");

    *(void**)&CObject_Create = (void*)aml->GetSym(pGTASA, "_ZN7CObject6CreateEi");
    *(void**)&CWorld_Add = (void*)aml->GetSym(pGTASA, "_ZN6CWorld3AddEP7CEntity");
    *(void**)&CWorld_Remove = (void*)aml->GetSym(pGTASA, "_ZN6CWorld6RemoveEP7CEntity");
    *(void**)&CEntity_Delete = (void*)aml->GetSym(pGTASA, "_ZN7CEntityD2Ev");
    *(void**)&CPed_GetBonePosition = (void*)aml->GetSym(pGTASA, "_ZN4CPed15GetBonePositionER7CVectorjb");
    *(void**)&CAnimManager_BlendAnimation = (void*)aml->GetSym(pGTASA, "_ZN12CAnimManager14BlendAnimationEP7RpClump12AssocGroupId11AnimationIdf");
    *(void**)&CStreaming_RequestModel = (void*)aml->GetSym(pGTASA, "_ZN10CStreaming12RequestModelEii");
    *(void**)&CStreaming_LoadAllRequestedModels = (void*)aml->GetSym(pGTASA, "_ZN10CStreaming22LoadAllRequestedModelsEb");

    *(void**)&CCamera_TakeControl = (void*)aml->GetSym(pGTASA, "_ZN7CCamera11TakeControlEP7CEntityssi");
    *(void**)&CCamera_SetCamPositionForFixedMode = (void*)aml->GetSym(pGTASA, "_ZN7CCamera27SetCamPositionForFixedModeERK7CVectorS2_");
    *(void**)&CCamera_RestoreWithJumpCut = (void*)aml->GetSym(pGTASA, "_ZN7CCamera18RestoreWithJumpCutEv");

    uintptr_t gameProcessAddr = aml->GetSym(pGTASA, "_ZN5CGame7ProcessEv");
    if (gameProcessAddr) {
        aml->Hook((void*)gameProcessAddr, (void*)CGame_Process_hook, (void**)&CGame_Process_orig);
    }
}
