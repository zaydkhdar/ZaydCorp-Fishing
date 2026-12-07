
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <atomic>

MYMOD(net.zaydcorp.mansionescape, Mansion Escape, 1.0, ZaydCorp)
NEEDGAME(com.rockstargames.gtasa)

static std::atomic<bool> g_respawnRequested(false);

static void OnRespawnConfirm(bool yes, void* data)
{
    if (yes)
    {
        g_respawnRequested.store(true);
    }
}

ON_MOD_LOAD()
{
    logger->SetTag("MansionEscape");

    logger->Info("Mansion Escape loaded.");

    aml->ShowConfirmDialog(
        "Mansion Escape",
        "Request hospital respawn?",
        OnRespawnConfirm,
        nullptr,
        "RESPAWN",
        "CANCEL"
    );
}
