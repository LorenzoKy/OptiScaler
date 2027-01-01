#include "pch.h"

#include "Patcher.h"

#include "Config.h"
#include "State.h"
#include "proxies/KernelBase_Proxy.h"

typedef bool (*PFN_PatchResult)(void);
// Newer than PatchResult, older OptiPatcher builds do not have it
typedef int (*PFN_TryPatch)(void);

// Return values of TryPatch
enum class PatchStatus : int
{
    NothingToPatch = 0,
    Pending = 1,
    Patched = 2,
};

static std::atomic<PFN_TryPatch> _pending = nullptr;
static std::atomic_flag _retrying;

static void OnPatched()
{
    LOG_INFO("Game patching is successful");
    State::Instance().isOptiPatcherSucceed = true;

    LOG_INFO("Disabling spoofing");

    if (!Config::Instance()->DxgiSpoofing.has_value())
        Config::Instance()->DxgiSpoofing.set_volatile_value(false);

    if (!Config::Instance()->VulkanSpoofing.has_value() || !Config::Instance()->VulkanSpoofing.value_for_config())
        Config::Instance()->VulkanSpoofing.set_volatile_value(false);

    if (!Config::Instance()->VulkanExtensionSpoofing.has_value())
        Config::Instance()->VulkanExtensionSpoofing.set_volatile_value(false);
}

static void TryPatch(PFN_TryPatch tryPatch)
{
    switch (static_cast<PatchStatus>(tryPatch()))
    {
    case PatchStatus::Patched:
        _pending = nullptr;
        OnPatched();
        break;

    case PatchStatus::Pending:
        if (_pending.exchange(tryPatch) == nullptr)
            LOG_INFO("The patcher didn't find the game's code, trying again in case the exe is still packed");
        break;

    default:
        if (_pending.exchange(nullptr) != nullptr)
            LOG_INFO("The patcher gave up");
        break;
    }
}

void Patcher::OnLoaded(HMODULE plugin, bool staticLoad)
{
    auto patchResult = (PFN_PatchResult) KernelBaseProxy::GetProcAddress_()(plugin, "PatchResult");

    if (patchResult == nullptr)
        return;

    if (patchResult())
    {
        OnPatched();
        return;
    }

    if (!staticLoad)
        return;

    if (auto tryPatch = (PFN_TryPatch) KernelBaseProxy::GetProcAddress_()(plugin, "TryPatch"); tryPatch != nullptr)
        TryPatch(tryPatch);
}

void Patcher::Retry()
{
    if (_pending.load() == nullptr)
        return;

    // OptiScaler's own devices and factories
    if (State::Instance().isShuttingDown || State::Instance().creatingD3DDevice ||
        State::Instance().creatingVulkanInstance || State::Instance().skipDxgiLoadChecks)
    {
        return;
    }

    // Not waiting for another thread's try, this one may hold the loader lock
    if (_retrying.test_and_set())
        return;

    if (auto tryPatch = _pending.load(); tryPatch != nullptr)
        TryPatch(tryPatch);

    _retrying.clear();
}

bool Patcher::IsPending() { return _pending.load() != nullptr; }

void Patcher::Shutdown() { _pending = nullptr; }
