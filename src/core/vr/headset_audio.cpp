#include "core/vr/headset_audio.h"

#include "core/util/log.h"
#include "core/vr/audio_endpoint.h"

#include <openvr.h>
#include <windows.h>

#include <atomic>

namespace bvr::vr::headset_audio {
namespace {

GUID g_guid{};
std::atomic<bool> g_known{false}; // g_guid is written once, before this

using InitFn = uint32_t(__cdecl*)(::vr::EVRInitError*, ::vr::EVRApplicationType, const char*);
using InterfaceFn = void*(__cdecl*)(const char*, ::vr::EVRInitError*);
using ShutdownFn = void(__cdecl*)();

// openvr_api.dll ships beside the mod, for the SteamVR shim.
HMODULE load_openvr() {
    HMODULE self = nullptr;
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&load_openvr), &self) ||
        !GetModuleFileNameW(self, path, MAX_PATH))
        return nullptr;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return nullptr;
    *slash = 0;
    return LoadLibraryW((std::wstring(path) + L"\\openvr_api.dll").c_str());
}

std::string read_endpoint(InterfaceFn get) {
    char id[512] = {};
    ::vr::EVRInitError err = ::vr::VRInitError_None;
    // The output picked by hand in SteamVR's audio settings goes before the headset's own.
    if (auto* s = static_cast<::vr::IVRSettings*>(get(::vr::IVRSettings_Version, &err))) {
        ::vr::EVRSettingsError se = ::vr::VRSettingsError_None;
        const bool picked =
            s->GetBool(::vr::k_pch_audio_Section, ::vr::k_pch_audio_EnablePlaybackDeviceOverride_Bool, &se);
        if (picked && se == ::vr::VRSettingsError_None) {
            s->GetString(::vr::k_pch_audio_Section, ::vr::k_pch_audio_PlaybackDeviceOverride_String, id, sizeof id, &se);
            if (se == ::vr::VRSettingsError_None && id[0]) return id;
        }
    }
    if (auto* sys = static_cast<::vr::IVRSystem*>(get(::vr::IVRSystem_Version, &err))) {
        ::vr::ETrackedPropertyError pe = ::vr::TrackedProp_Success;
        sys->GetStringTrackedDeviceProperty(::vr::k_unTrackedDeviceIndex_Hmd,
                                            ::vr::Prop_Audio_DefaultPlaybackDeviceId_String, id, sizeof id, &pe);
        if (pe == ::vr::TrackedProp_Success) return id;
        BVR_LOG("[audio] SteamVR names no output for the headset (property error %d)", static_cast<int>(pe));
    }
    return {};
}

}

std::wstring ask_steamvr() {
    HMODULE m = load_openvr();
    const auto init = m ? reinterpret_cast<InitFn>(GetProcAddress(m, "VR_InitInternal2")) : nullptr;
    const auto get = m ? reinterpret_cast<InterfaceFn>(GetProcAddress(m, "VR_GetGenericInterface")) : nullptr;
    const auto shutdown = m ? reinterpret_cast<ShutdownFn>(GetProcAddress(m, "VR_ShutdownInternal")) : nullptr;
    std::string id;
    if (init && get && shutdown) {
        ::vr::EVRInitError err = ::vr::VRInitError_None;
        // A background application never starts SteamVR.
        // shortcut: a SteamVR that the game itself starts is asked too early, so that run keeps the default output;
        // ask again from another process if that turns out to matter.
        init(&err, ::vr::VRApplication_Background, nullptr);
        if (err == ::vr::VRInitError_None) {
            id = read_endpoint(get);
            shutdown();
        } else {
            BVR_LOG("[audio] SteamVR is not running yet (error %d): the game keeps Windows' default output",
                    static_cast<int>(err));
        }
    } else {
        BVR_LOG("[audio] no openvr_api.dll beside the mod: the headset's output is unknown");
    }
    if (m) FreeLibrary(m);
    return std::wstring(id.begin(), id.end()); // an endpoint id is ASCII
}

void offer(const wchar_t* endpointId, const char* source) {
    if (g_known.load(std::memory_order_acquire) || !endpointId || !endpointId[0]) return;
    GUID g{};
    if (!audio_endpoint::guid_of(endpointId, g)) {
        BVR_LOG("[audio] %s names an output that is not an endpoint id: '%ls'", source, endpointId);
        return;
    }
    g_guid = g;
    g_known.store(true, std::memory_order_release);
    BVR_LOG("[audio] the headset's output, from %s: %ls", source, endpointId);
}

bool endpoint(GUID& out) {
    if (!g_known.load(std::memory_order_acquire)) return false;
    out = g_guid;
    return true;
}

}
