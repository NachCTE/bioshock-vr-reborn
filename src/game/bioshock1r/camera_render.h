#pragma once
// The research camera drawn by the mod (2026-12-16). The engine will not load the camera's mesh outside the four maps
// that hold it, so the mod reads it out of the game's files itself (camera_model.h) and draws it in the hands' pass:
// right after each of the game's draws of the hands, with the hands' own constants still bound (their worldViewProj,
// mesh space to clip, and their eye position), on the right hand bone as the hands were last skinned
// (palette::drawn_right_hand). So it moves, mirrors and hides with the drawn hand, and the hands' depth buffer sorts
// it against the fingers. The hands are skinned on the CPU: their vertex shader has no bones, only worldViewProj.
#include "core/hooks/pattern_scan.h"
#include <cstdint>
struct ID3D11DeviceContext;

namespace bvr::b1r::camera_render {

struct Camera {
    bool on = false;
    bool left = false;             // in the left hand: the right hand's placement, mirrored
    float offsetUu[3] = {0, 0, 0}; // in R_grip's frame
    float turnDeg[3] = {0, 0, 0};  // about R_grip's x, then y, then z
    float scale = 1.0f;
    bool eyeValid = false;
    float eye[3] = {0, 0, 0}; // the head in the game's hands' mesh space: a hands draw whose own eye (its localEyePos)
                              // is far from it is another hands mesh's (the second hands), and gets no camera
};

void init(const bvr::pattern_scan::ProcessImage& image);
// Game thread, every frame: draw the camera this way, or not at all.
void set_camera(const Camera& c);
// Render thread, after each game DrawIndexed (temporal's draw tap).
void after_draw(ID3D11DeviceContext* ctx, unsigned indexCount);

} // namespace bvr::b1r::camera_render
