// controller_models.h - the player's real controllers, drawn while a menu is up. The runtime hands out the model of the
// controller that is held (XR_EXT_interaction_render_model), so the mod ships none. Each is a
// quad per eye where the controller is, over the menu's: the game's picture is not touched, and SteamVR puts every quad over
// every projection layer, whatever their order. A runtime without the extension shows no models.
// Everything here runs on the thread that submits frames.
#pragma once

#include <cstdint>
#include <iterator>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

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
    uint32_t eyeWidth = 0; // an eye image's pixels across, for draw_standing
    float opacity = 1.0f; // of the controllers draw() draws
};
// Writes up to `room` layers with the models to `out` and returns how many. They stay valid until the next call.
uint32_t draw(const Frame& frame, const XrCompositionLayerBaseHeader** out, uint32_t room);

// A model of the adapter's that stands in the room, as a quad per eye like the controllers: the compositor puts it where it
// puts a menu's quad. The eye images come after the head by some milliseconds, so what stands in them slides against a menu.
// `file` is a .glb beside the mod DLL, front along +z; its first picture is the colour, its second the normals (green down).
// Call it on each present while it is wanted, with `shown` false to load it only. False = there is no such model.
bool stand(const wchar_t* file, const float pos[3], const float quat[4], float widthM, bool shown);
// Writes its two layers to `out`, or none.
uint32_t draw_standing(const Frame& frame, const XrCompositionLayerBaseHeader** out, uint32_t room);

// Before the session is destroyed.
void release();

// Issue #79: both controllers in a still picture for a settings panel (the F10 Controls tab), from above and behind as
// in the hands, the left one in the left half. On the present thread with the game's device, like draw().
// The session comes from set_session (after xrCreateSession) or from the last draw().
void set_session(XrSession session);
// The controls the preview can point at; a runtime's file may name only some of them, or none.
inline constexpr const char* kPreviewParts[] = {"trigger", "stick", "a", "b", "x", "y", "menu", "grip", "thumbrest"};
// Each controller's half of the picture: this many times as high as wide. The camera frames the square at the top; the rest
// is room for the handle below it.
inline constexpr float kPreviewTall = 1.8f;
// How the picture frames our own model, for the panel's debug sliders; the defaults were set in the headset (issue #212).
// A runtime's model keeps kRuntimeTune (controller_models.cpp). Sideways values are the right controller's, mirrored for the left.
struct PreviewTune {
    float distance = 0.534f; // of the distance that shows the whole model
    float tilt = -1.094f, yaw = -1.459f; // the camera toward the head / the outer side, as a slope off face on
    float roll = -47.802f; // degrees
    float shiftX = -0.114f, shiftY = -0.069f; // the model in its half, in model radii
    float brightness = 4.0f; // of an untextured model's colours
    float part[std::size(kPreviewParts)][2] = {{}, {}, {}, {}, {}, {}, {0.147f, 0.5f}}; // each control's point, in tile widths: outward, down
};
PreviewTune& preview_tune(); // present thread
struct Anchor {
    int hand; // 0 left, 1 right
    const char* part; // from kPreviewParts
    float x, y; // in the picture, 0..1 from its top left
};
// The picture (owned here, `tile` wide per controller) and the anchors the file has. Null with no session, no
// models yet (asleep controllers, a runtime without the extension) or no GPU memory: the caller shows text only.
ID3D11ShaderResourceView* preview(ID3D11Device* device, ID3D11DeviceContext* context, uint32_t tile,
                                  std::vector<Anchor>& anchors);
// Frees the picture when no preview() came for `idleMs`. Any thread.
void preview_release_if_idle(uint64_t idleMs);

} // namespace bvr::vr::controller_models
#endif
