#include <mod/amlmod.h>
#include <mod/logger.h>
#include <cmath>

// --- GAME STRUCTURES ---
struct CVector {
    float x, y, z;
};

// --- CONSTANTS & IDS ---
#define ROD_BASIC 18632
#define ROD_PRO   18633
#define ROD_GOLD  18634

#define FISH_SMALL 1599
#define FISH_BLUE  1600
#define FISH_RED   1603
#define FISH_SHARK 1608
#define FISH_TURTLE 1609

// Port Coordinates
struct PortZone {
    const char* name;
    float x, y, z;
    float radius;
    int blipSprite;
};

PortZone g_Ports[] = {
    {"Los Santos Docks", 2737.0f, -2450.0f, 13.0f, 15.0f, 41},
    {"San Fierro Pier", -2000.0f, 200.0f, 35.0f, 20.0f, 41},
    {"Bayside Marina", -300.0f, 1500.0f, 5.0f, 25.0f, 41}
};
const int g_PortCount = sizeof(g_Ports) / sizeof(g_Ports[0]);

// --- ENGINE POINTERS & TYPES ---
uintptr_t pGTASA = 0;
void* g_pPlayer = nullptr;

// Define FindPlayerPed signature (takes an int, returns void*)
typedef void* (*FindPlayerPed_t)(int);
FindPlayerPed_t FindPlayerPed = nullptr;

// --- HOOKS ---
DECL_HOOKv(CRadar_DrawBlips) {
    CRadar_DrawBlips();
    for (int i = 0; i < g_PortCount; i++) {
        // Add your blip drawing logic here later
    }
}

// --- FISHING STATE MACHINE ---
enum FishingState {
    FS_IDLE,
    FS_NEAR_PORT,
    FS_CASTING,
    FS_WAITING_BITE,
    FS_REELING,
    FS_CAUGHT
};

FishingState g_State = FS_IDLE;
float g_Timer = 0.0f;
int g_CurrentRod = ROD_BASIC;
int g_TotalCaught = 0;

// --- HELPER FUNCTIONS ---
CVector GetPlayerPos() {
    if (!g_pPlayer) return {0, 0, 0};
    // Offset 0x14 is the standard position offset for CPed in GTA SA
    return *(CVector*)((uintptr_t)g_pPlayer + 0x14);
}

float Distance(CVector pos, float px, float py, float pz) {
    return std::sqrt(std::pow(pos.x - px, 2) + std::pow(pos.y - py, 2) + std::pow(pos.z - pz, 2));
}

// --- MAIN GAME LOOP HOOK ---
DECL_HOOKv(GameProcess) {
    GameProcess();
    
    // Update player pointer
    if (FindPlayerPed) {
        g_pPlayer = FindPlayerPed(0); // 0 is player index
    }

    if (!g_pPlayer) return;

    CVector pPos = GetPlayerPos();
    bool nearPort = false;

    for (int i = 0; i < g_PortCount; i++) {
        float dist = Distance(pPos, g_Ports[i].x, g_Ports[i].y, g_Ports[i].z);
        if (dist < g_Ports[i].radius) {
            nearPort = true;
            if (g_State == FS_IDLE) g_State = FS_NEAR_PORT;
            break;
        }
    }

    if (!nearPort && g_State == FS_NEAR_PORT) g_State = FS_IDLE;

    // Handle State Logic
    switch (g_State) {
        case FS_IDLE:
        case FS_CASTING:
        case FS_WAITING_BITE:
        case FS_CAUGHT:
            // Empty cases to suppress compiler warning
            break;
            
        case FS_NEAR_PORT:
            // Draw UI: "Press [ACTION] to Fish at [Port Name]"
            break;
            
        case FS_REELING:
            g_Timer += 0.016f;
            if (g_Timer > 0.1f) {
                // Handle reel input
            }
            break;
    }
}

// --- MOD LOAD ---
ON_MOD_LOAD() {
    pGTASA = aml->GetLib("libGTASA.so");
    
    if (pGTASA) {
        // Hook Radar
        HOOKSYM(CRadar_DrawBlips, pGTASA, "_ZN6CRadar10DrawBlipsEv");
        
        // Hook Game Loop
        HOOKSYM(GameProcess, pGTASA, "_Z11GameProcessv");
        
        // Resolve FindPlayerPed (ARM64 signature)
        FindPlayerPed = (FindPlayerPed_t)aml->GetSym(pGTASA, "_Z13FindPlayerPedi");
    }
    
    logger->Info("ZaydCorp Fishing Expanded loaded. Ports: %d", g_PortCount);
}
