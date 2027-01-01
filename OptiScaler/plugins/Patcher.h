#pragma once

#include "SysUtils.h"

// OptiPatcher, or any other plugin with its exports. It patches the game's checks when it's loaded, for an exe that
// gets unpacked after that it's asked again before the game looks for GPUs.
class Patcher
{
  public:
    // Reads the result of a loaded plugin. staticLoad: before the exe's own code ran, it can still be packed.
    static void OnLoaded(HMODULE plugin, bool staticLoad);

    // Asks a patcher that didn't find the game's code again. For places the game goes through early.
    static void Retry();

    static bool IsPending();

    // Before the plugins are unloaded
    static void Shutdown();
};
