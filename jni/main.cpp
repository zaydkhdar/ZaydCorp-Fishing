#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>

// --- GAME STRUCTURES (Simplified for context) ---
class CObject;
class CPed;
class CPlayerPed;
class CRadar;

// --- CONSTANTS & IDS ---
// Better Rods
#define ROD_BASIC 18632     // Standard Fishing Rod
#define ROD_PRO   18633     // Pro Rod (Custom ID assumed, use a valid object)
#define ROD_GOLD  18634     // Golden Rod

// Better Fish (1599-1609 are standard SA-MP fish objects)
#define FISH_SMALL 1599
#define FISH_BLUE  1600
#define FISH_RED   1603
#define FISH_SHARK 1608
#define FISH_TURTLE 1609

// Port Coordinates (X, Y, Z, Radius)
struct PortZone {
    const char* name;
    float x, y, z;
    float radius;
    int blipSprite; // e.g., 20 for Fire, 41 for Boat
};

PortZone g_Ports[] = {
    {"Los Santos Docks", 2737.0f, -2450.0f, 13.0f, 15.0f, 41}, // Boat Icon
    {"San Fierro Pier", -2000.0f, 200.0f, 35.0f, 20.0f, 41},
    {"Bayside Marina", -300.0f, 1500.0f, 5.0f, 25.0f, 41}
};
const int g_PortCount = sizeof(g_Ports) / sizeof(g_Ports[0]);

// --- HOOKS & ENGINE POINTERS ---
uintptr_t pGTASA = 0;
CPlayerPed* g_pPlayer = nullptr;

// Radar Hook (CRadar::DrawBlips)
DECL_HOOKv(CRadar_DrawBlips) {
    CRadar_DrawBlips(); // Call original
    // Draw custom port blips here
    for (int i = 0; i < g_PortCount; i++) {
        // Use CRadar::AddBlip or internal function to draw g_Ports[i].blipSprite at g_Ports[i].x/y
        // (Requires signature resolution for CRadar::AddBlip)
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

// --- NPC FISHERMEN SPAWNING ---
void SpawnPortFishermen() {
    for (int i = 0; i < g_PortCount; i++) {
        // Check if a ped already exists at this port
        // Spawn a CPed at g_Ports[i].x, y, z
        // Give them ROD_BASIC
        // Apply "FishingIdle" animation (requires CPed::SetAnimation)
    }
}

// --- MAIN GAME LOOP HOOK ---
DECL_HOOKv(GameProcess) {
    GameProcess(); // Original game tick
    
    if (!g_pPlayer) g_pPlayer = (CPlayerPed*)FindPlayerPed();

    // Check if player is near a port
    bool nearPort = false;
    for (int i = 0; i < g_PortCount; i++) {
        float dist = Distance(g_pPlayer->GetPosition(), g_Ports[i]);
        if (dist < g_Ports[i].radius) {
            nearPort = true;
            if (g_State == FS_IDLE) g_State = FS_NEAR_PORT;
            break;
        }
    }
    if (!nearPort && g_State == FS_NEAR_PORT) g_State = FS_IDLE;

    // Handle State Logic
    switch (g_State) {
        case FS_NEAR_PORT:
            // Draw UI: "Press [ACTION] to Fish at [Port Name]"
            break;
        case FS_REELING:
            g_Timer += 0.016f; // Assuming 60fps
            if (g_Timer > 0.1f) {
                // Handle reel input
                // Add progress
            }
            break;
    }
}

// --- MOD LOAD ---
ON_MOD_LOAD() {
    pGTASA = aml->GetLib("libGTASA.so");
    
    // Hook Radar
    HOOKSYM(CRadar_DrawBlips, pGTASA, "_ZN6CRadar10DrawBlipsEv");
    
    // Hook Game Loop (Update)
    HOOKSYM(GameProcess, pGTASA, "_Z11GameProcessv");
    
    // Spawn NPCs
    SpawnPortFishermen();
    
    logger->Info("ZaydCorp Fishing Expanded loaded. Ports: %d", g_PortCount);
}
