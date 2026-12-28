#pragma once
// The research camera drawn by the mod (2026-12-16). The engine will not load the camera's mesh outside the four maps
// that hold it, so the mod reads it out of the game's files itself (camera_model.h) and draws it in the hands' pass:
// right after each of the game's draws of the hands, with the hands' own constants still bound (their worldViewProj,
// mesh space to clip, and their eye position), on the right hand bone as the hands were last skinned
// (palette::drawn_right_hand). So it moves, mirrors and hides with the drawn hand, and the hands' depth buffer sorts
// it against the fingers. The hands are skinned on the CPU: their vertex shader has no bones, only worldViewProj.
#include "core/hooks/pattern_scan.h"
#include "game/bioshock1r/mirror_math.h"

#include <cstdint>
struct ID3D11DeviceContext;
struct ID3D11DepthStencilView;
struct ID3D11Texture2D;

namespace bvr::b1r::camera_render {

struct Camera {
    bool on = false;
    bool left = false;             // in the left hand: the right hand's placement, mirrored
    float offsetUu[3] = {0, 0, 0}; // in R_grip's frame
    float turnDeg[3] = {0, 0, 0};  // about R_grip's x, then y, then z
    float scale = 1.0f;
    // The screen on the camera's back (2026-12-16): drawn in the hands' pass, so the hand and the camera hide it as
    // they should. Its picture is this eye's own scene, as it was right before the hands were drawn, seen from the
    // lens through the cone. In the model's units before its size: across (x), up (z), out from the back face.
    bool screenOn = false;
    float screenAt[3] = {0, 0, 0};
    float screenHalf = 11.0f;
    float tanHalfCone = 0.4663f; // tan(25 deg)
    float flash = 0.0f;          // 0..1, the shutter
    bool screenSquare = false;   // the screen's shape: round or square, its frame the same shape
    bool eyeValid = false;
    float eye[3] = {0, 0, 0}; // the head in the game's hands' mesh space: a hands draw whose own eye (its localEyePos)
                              // is far from it is another hands mesh's, and gets no camera
    bool eye2Valid = false;
    float eye2[3] = {0, 0, 0}; // the same in the second hands' space, while they are up: a draw nearer to it is theirs
};

void init(const bvr::pattern_scan::ProcessImage& image);
// Game thread, every frame: draw the camera this way, or not at all.
void set_camera(const Camera& c);
// The camera's body in the right wrist's bone frame, as it is drawn there; false while there is no camera.
bool body_in_wrist(mirror::Aff* out);
// The camera cannot be drawn (its model was not read): the game's own lens is then the only viewfinder.
bool failed();
// Any thread, as the shutter goes: forget the last photo and, with `wanted`, take one from the lens at the next eye
// pass.
void take_photo(bool wanted);
// Render thread: draws the photo into the grading card's window in the HUD's picture. The card leaves its window
// see-through, since flat it stands over the frozen view the photo was taken of.
void draw_card_photo(ID3D11DeviceContext* ctx, ID3D11Texture2D* hud, uint32_t w, uint32_t h);
bool dropped_draw(); // render thread: this draw is the foreground's and is left out
// Render thread, before / after each game DrawIndexed (temporal's draw tap).
void before_draw(ID3D11DeviceContext* ctx, unsigned indexCount);
void on_clear(ID3D11DepthStencilView* dsv, unsigned flags); // a depth-stencil clear
void after_draw(ID3D11DeviceContext* ctx, unsigned indexCount);

} // namespace bvr::b1r::camera_render
