#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>
#include <cmath>
#include <cstdlib>
#include <ctime>

// 1. Register Plugin Info for AML
MYMODCFG(net.zaydcorp.gtasa.fishing, ZaydCorp Fishing, 1.0.0, Zayd Corp)

// 2. Game Library & Function Pointers (GTA SA 2.10 ARM64)
uintptr_t pGTASA = 0;

// Hooked CGame::Process (runs every frame)
void (*CGame_Process_orig)();

// Native GTA SA functions resolved via dlsym
void* (*FindPlayerPed)(int playerId) = nullptr;
float (*CWaterLevel_GetWaterLevelNoWaves)(float x, float y, float z, float* pWaterZ, float* arg5, float* arg6) = nullptr;
void  (*CHud_SetHelpMessage)(const char* text, bool quickMessage, bool permanent, bool addToBrief) = nullptr;

// 3. Fishing State Machine
enum FishingState {
    STATE_IDLE = 0,
    STATE_CASTING,
    STATE_WAITING_FOR_BITE,
    STATE_BITE_ACTIVE
};

FishingState currentState = STATE_IDLE;
float stateTimer = 0.0f;
float targetBiteTime = 0.0f;
int fishCaughtCount = 0;

// Helper: Extract player XYZ coordinates from CPed CPlaceable matrix (ARM64 offset)
void GetPedPosition(void* ped, float& outX, float& outY, float& outZ) {
    if (!ped) return;
    // In GTA SA 2.10 64-bit, CEntity->m_matrix pointer is at offset 0x18, pos is at +0x30
    uintptr_t matrixPtr = *(uintptr_t*)((uintptr_t)ped + 0x18);
    if (matrixPtr) {
        outX = *(float*)(matrixPtr + 0x30);
        outY = *(float*)(matrixPtr + 0x34);
        outZ = *(float*)(matrixPtr + 0x38);
    } else {
        // Fallback simple pos at offset 0x4
        outX = *(float*)((uintptr_t)ped + 0x4);
        outY = *(float*)((uintptr_t)ped + 0x8);
        outZ = *(float*)((uintptr_t)ped + 0xC);
    }
}

// Helper: Give player cash (CPlayerInfo::m_nMoney in 2.10)
void AddPlayerCash(int amount) {
    // Player 0 CPlayerInfo structure is located in CWorld::Players
    uintptr_t worldPlayers = aml->GetSym(pGTASA, "_ZN6CWorld7PlayersE");
    if (worldPlayers) {
        // m_nMoney offset in CPlayerInfo (64-bit)
        int* pMoney = (int*)(worldPlayers + 0xB8);
        *pMoney += amount;
    }
}

// 4. Main Update Loop (Runs every frame)
void CGame_Process_hook() {
    CGame_Process_orig(); // Always call original game logic first

    if (!FindPlayerPed) return;
    void* playerPed = FindPlayerPed(-1);
    if (!playerPed) return;

    float px = 0, py = 0, pz = 0;
    GetPedPosition(playerPed, px, py, pz);

    // Check water 3.0 units in front of CJ
    float waterZ = -100.0f;
    bool nearWater = false;
    if (CWaterLevel_GetWaterLevelNoWaves) {
        // Check a small radius around the player for deep water
        for (float dx = -3.5f; dx <= 3.5f; dx += 3.5f) {
            for (float dy = -3.5f; dy <= 3.5f; dy += 3.5f) {
                if (CWaterLevel_GetWaterLevelNoWaves(px + dx, py + dy, pz, &waterZ, nullptr, nullptr)) {
                    if (fabs(pz - waterZ) < 2.5f) {
                        nearWater = true;
                        break;
                    }
                }
            }
        }
    }

    // Approximate frame delta (assuming ~30-60 FPS)
    float dt = 0.016f;

    switch (currentState) {
        case STATE_IDLE:
            if (nearWater) {
                // Trigger fishing automatically when standing still at water's edge for 2 seconds
                stateTimer += dt;
                if (stateTimer >= 2.0f) {
                    currentState = STATE_CASTING;
                    stateTimer = 0.0f;
                    if (CHud_SetHelpMessage) {
                        CHud_SetHelpMessage("Zayd Corp Fishing: Line cast! Stay near the water...", true, false, false);
                    }
                }
            } else {
                stateTimer = 0.0f;
            }
            break;

        case STATE_CASTING:
            stateTimer += dt;
            if (stateTimer >= 1.0f) {
                currentState = STATE_WAITING_FOR_BITE;
                stateTimer = 0.0f;
                targetBiteTime = 3.0f + (rand() % 5); // 3 to 7 seconds
            }
            break;

        case STATE_WAITING_FOR_BITE:
            if (!nearWater) {
                // Player walked away
                currentState = STATE_IDLE;
                stateTimer = 0.0f;
                if (CHud_SetHelpMessage) {
                    CHud_SetHelpMessage("Fishing cancelled: You moved away from the water.", true, false, false);
                }
                break;
            }

            stateTimer += dt;
            if (stateTimer >= targetBiteTime) {
                currentState = STATE_BITE_ACTIVE;
                stateTimer = 0.0f;
                if (CHud_SetHelpMessage) {
                    CHud_SetHelpMessage("~g~FISH ON THE HOOK! Reeling it in...", true, false, false);
                }
            }
            break;

        case STATE_BITE_ACTIVE:
            stateTimer += dt;
            if (stateTimer >= 1.5f) {
                fishCaughtCount++;
                int reward = 150 + (rand() % 350); // $150 - $500 per fish
                AddPlayerCash(reward);

                char msg[128];
                snprintf(msg, sizeof(msg), "Caught a fish! +$%d (Total caught: %d)", reward, fishCaughtCount);
                if (CHud_SetHelpMessage) {
                    CHud_SetHelpMessage(msg, true, false, false);
                }

                // Reset cooldown
                currentState = STATE_IDLE;
                stateTimer = -3.0f; // 3 second cooldown before next cast
            }
            break;
    }
}

// 5. Plugin Entry Point (Called by AML on Game Boot)
extern "C" void OnModLoad() {
    srand(time(nullptr));
    logger->SetTag("ZaydCorpFishing");
    logger->Info("Initializing Zayd Corp Fishing Plugin for GTA SA 2.10...");

    pGTASA = aml->GetLib("libGTASA.so");
    if (!pGTASA) {
        logger->Error("Failed to find libGTASA.so!");
        return;
    }

    // Resolve exported C++ symbols in libGTASA.so (ARM64)
    *(void**)&FindPlayerPed = (void*)aml->GetSym(pGTASA, "_Z13FindPlayerPedi");
    *(void**)&CWaterLevel_GetWaterLevelNoWaves = (void*)aml->GetSym(pGTASA, "_ZN11CWaterLevel22GetWaterLevelNoWavesEfffPfS0_S0_");
    *(void**)&CHud_SetHelpMessage = (void*)aml->GetSym(pGTASA, "_ZN4CHud14SetHelpMessageEPKcbbb");

    // Hook CGame::Process
    uintptr_t gameProcessAddr = aml->GetSym(pGTASA, "_ZN5CGame7ProcessEv");
    if (gameProcessAddr) {
        aml->Hook((void*)gameProcessAddr, (void*)CGame_Process_hook, (void**)&CGame_Process_orig);
        logger->Info("Hooked CGame::Process successfully!");
    } else {
        logger->Error("Could not locate CGame::Process symbol!");
    }
}
