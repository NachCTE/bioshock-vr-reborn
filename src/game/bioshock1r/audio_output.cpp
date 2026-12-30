#include "game/bioshock1r/audio_output.h"

#include "core/util/log.h"
#include "core/vr/audio_endpoint.h"
#include "core/vr/headset_audio.h"

#include <MinHook.h>
#include <windows.h>

// FMOD plays the game's sound (WASAPI) and Bink the films' (a DirectSound device the game opens for it). Both start on
// Windows' default output. FMOD can move while it runs. The DirectSound device is opened once, just before the first
// Present: the runtime is asked seconds earlier, and one that answers later than that leaves the films where they were.
namespace bvr::b1r::audio_output {
namespace {

// fmodex.dll's C++ API: __stdcall, `this` first.
using UpdateFn = int(__stdcall*)(void* system);
using SetDriverFn = int(__stdcall*)(void* system, int driver);
using GetDriverFn = int(__stdcall*)(void* system, int* driver);
using DriverInfoFn = int(__stdcall*)(void* system, int driver, char* name, int nameLen, GUID* guid);
using DirectSoundFn = HRESULT(WINAPI*)(const GUID* device, void** out, IUnknown* outer);

UpdateFn g_update = nullptr;
SetDriverFn g_setDriver = nullptr;
GetDriverFn g_getDriver = nullptr;
GetDriverFn g_numDrivers = nullptr;
DriverInfoFn g_driverInfo = nullptr;
DirectSoundFn g_directSound = nullptr;

// The game itself picks a driver again when an output appears or goes away (its FMOD device-list
// callback), so the headset's output is put in its place here and not only once.
int __stdcall set_driver_detour(void* system, int driver) {
    GUID want{};
    int count = 0;
    if (!vr::headset_audio::endpoint(want) || g_numDrivers(system, &count)) return g_setDriver(system, driver);
    const int ours = vr::audio_endpoint::pick(count, want, driver, [&](int i, GUID& g) {
        return g_driverInfo(system, i, nullptr, 0, &g) == 0;
    });
    const int r = g_setDriver(system, ours);
    char name[128] = {};
    g_driverInfo(system, ours, name, sizeof name, nullptr);
    BVR_LOG("[audio] FMOD plays on driver %d of %d, '%s' (the game asked for %d): %d", ours, count, name, driver, r);
    return r && ours != driver ? g_setDriver(system, driver) : r;
}

int __stdcall update_detour(void* system) {
    static bool moved = false; // the game thread
    GUID want{};
    if (!moved && vr::headset_audio::endpoint(want)) {
        moved = true;
        int now = 0;
        if (g_getDriver(system, &now) == 0) set_driver_detour(system, now);
    }
    return g_update(system);
}

HRESULT WINAPI direct_sound_detour(const GUID* device, void** out, IUnknown* outer) {
    GUID want{};
    if (!device && vr::headset_audio::endpoint(want)) {
        const HRESULT hr = g_directSound(&want, out, outer);
        BVR_LOG("[audio] the films' DirectSound on the headset's output: 0x%08lX", static_cast<unsigned long>(hr));
        if (SUCCEEDED(hr)) return hr;
    } else if (!device) {
        BVR_LOG("[audio] the films' DirectSound on Windows' default output: the runtime has named none so far");
    }
    return g_directSound(device, out, outer);
}

bool hook(void* target, void* detour, void** orig, const char* what) {
    MH_STATUS st = target ? MH_CreateHook(target, detour, orig) : MH_ERROR_FUNCTION_NOT_FOUND;
    if (st == MH_OK) st = MH_EnableHook(target);
    if (st != MH_OK) BVR_LOG("[audio] hooking %s failed: %s", what, MH_StatusToString(st));
    return st == MH_OK;
}

}

void install() {
    if (HMODULE ds = GetModuleHandleW(L"dsound.dll"))
        hook(reinterpret_cast<void*>(GetProcAddress(ds, "DirectSoundCreate8")),
             reinterpret_cast<void*>(&direct_sound_detour), reinterpret_cast<void**>(&g_directSound),
             "DirectSoundCreate8");
    HMODULE m = GetModuleHandleW(L"fmodex.dll");
    const auto proc = [m](const char* name) { return m ? reinterpret_cast<void*>(GetProcAddress(m, name)) : nullptr; };
    g_getDriver = reinterpret_cast<GetDriverFn>(proc("?getDriver@System@FMOD@@QAG?AW4FMOD_RESULT@@PAH@Z"));
    g_numDrivers = reinterpret_cast<GetDriverFn>(proc("?getNumDrivers@System@FMOD@@QAG?AW4FMOD_RESULT@@PAH@Z"));
    g_driverInfo = reinterpret_cast<DriverInfoFn>(
        proc("?getDriverInfo@System@FMOD@@QAG?AW4FMOD_RESULT@@HPADHPAUFMOD_GUID@@@Z"));
    if (!g_getDriver || !g_numDrivers || !g_driverInfo) {
        BVR_LOG("[audio] fmodex.dll (%p) lacks the driver calls: the game's sound stays on Windows' default output",
                static_cast<void*>(m));
        return;
    }
    if (hook(proc("?setDriver@System@FMOD@@QAG?AW4FMOD_RESULT@@H@Z"), reinterpret_cast<void*>(&set_driver_detour),
             reinterpret_cast<void**>(&g_setDriver), "FMOD setDriver"))
        hook(proc("?update@System@FMOD@@QAG?AW4FMOD_RESULT@@XZ"), reinterpret_cast<void*>(&update_detour),
             reinterpret_cast<void**>(&g_update), "FMOD update");
}

}
