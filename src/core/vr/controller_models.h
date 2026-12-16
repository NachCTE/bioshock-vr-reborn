// controller_models.h - the player's real controllers, drawn while a menu is up. The runtime hands out the model of the
// controller that is held (XR_EXT_interaction_render_model), so the mod ships none. Each is a
// quad per eye where the controller is, over the menu's: the game's picture is not touched, and SteamVR puts every quad over
// every projection layer, whatever their order. A runtime without the extension shows no models.
// Everything here runs on the thread that submits frames.
#pragma once

#include <cstdint>

struct ID3D11Device;
struct ID3D11DeviceContext;

#ifdef BVR_WITH_OPENXR
#include <openxr/openxr.h>

namespace bvr::vr::controller_models {

// What the instance must enable, all of them or none.
inline constexpr const char* kExtensions[3] = {XR_EXT_UUID_EXTENSION_NAME, XR_EXT_RENDER_MODEL_EXTENSION_NAME,
                                               XR_EXT_INTERACTION_RENDER_MODEL_EXTENSION_NAME};

// After the instance is made with them.
void set_instance(XrInstance instance);
// XR_TYPE_EVENT_DATA_INTERACTION_RENDER_MODELS_CHANGED_EXT: the controllers were swapped.
void on_changed();

struct Frame {
    XrSession session;
    XrSpace space; // the layers'
    XrTime time;
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    int64_t format; // the eye swapchains': R8G8B8A8, sRGB or not
};
// Writes up to `room` layers with the models to `out` and returns how many. They stay valid until the next call.
uint32_t draw(const Frame& frame, const XrCompositionLayerBaseHeader** out, uint32_t room);

// Before the session is destroyed.
void release();

} // namespace bvr::vr::controller_models
#endif
