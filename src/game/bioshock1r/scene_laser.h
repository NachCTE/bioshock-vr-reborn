#pragma once
// Prototype (#141): the aim laser drawn as geometry inside the game's own scene pass, before its tone map, against the
// game's depth - so walls, hands and guns cover it. Off by default; `scenelaser on|off`. Beams only: the reticle, the
// dots style and the grenade arc stay with the XR quads. Used only while DLSS, DLAA and AFW are off (with them on, the
// laser is already in the eye image: laser_draw.h).

struct ID3D11DeviceContext;

namespace bvr::b1r::laser_draw {
struct Segment;
}

namespace bvr::b1r::scene_laser {

// Game thread: the camera of the eye about to be built and that build's beams.
void note(const float loc[3], const laser_draw::Segment& s);
// Render thread: before the game binds another render target.
void on_setrt(ID3D11DeviceContext* ctx);
void command(const char* args);
// Any thread: this beam is drawn in the scene, so its XR quads must stand down.
bool draws(const laser_draw::Segment& s, bool second);

} // namespace bvr::b1r::scene_laser
