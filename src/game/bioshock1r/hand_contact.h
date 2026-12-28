#pragma once
// The hands in the world (2026-12-14).
//
// Depth: the engine draws the viewmodel (arms, weapon) into viewport depth [0, 0.010] (ENGINE_NOTES "the scene
// depth and the cameras"), so it always wins the depth test and a wall in front of the hands never covers them.
// Under VR the hands are placed at the controllers, at their true distance, so that slice is only wrong: each
// viewmodel draw gets the full [0, 1] range while it runs, and the game's viewport is put back after it. The
// hands then go behind walls like anything else.
//
// Contact: each frame, the path each hand moved along is traced through the world (ULevel::SingleLineCheck, patterns.h).
// A Havok prop on it is pushed with the hand's speed (Actor.HavokImpartImpulse) and the controller buzzes. A hand
// that goes into world geometry buzzes once.
//
// Solid hands: the hand is a chain - head to wrist, wrist to knuckles, knuckles to the held weapon's tip - traced
// against the world each frame. A link that meets geometry moves the whole hand back by what went in, through
// core's hand offset (set_hand_offset), so the drawn arm, the weapon, the aim ray and the laser all stop at the
// surface. The head in geometry fades the view out (core's comfort veil), or stops at the surface (clamp_head).

#include "frame_context.h"

struct ID3D11DeviceContext;

namespace bvr::b1r::hand_contact {

// Render thread, around each game DrawIndexed (temporal.cpp's draw tap).
void before_draw(ID3D11DeviceContext* ctx);
void after_draw(ID3D11DeviceContext* ctx);
// The draw that just ran was the viewmodel's, widened (between before_draw and after_draw).
bool drew_hands();
// The squeezed range is being widened: the hands' stored depth is already true.
bool depth_on();

// Game thread, once per frame after the frame context is published, BEFORE the hands' consumers read the poses.
void on_calcview(const FrameContext& ctx);
// Game thread, CalcView: where the line from `base` (the body's eye) to `head` (UU) meets world geometry, the veil
// closes with the depth past it - or, in the stop mode, `head` is moved back there (true). Call every gameplay frame.
bool clamp_head(void* pawn, const float base[3], float head[3]);
void on_world_change();
// 2026-12-15: how far along the ray from `start` (unit `dir`, UU) the first world surface or actor is, for the aim
// laser and the reticle; `maxUu` when nothing is within it, < 0 when the trace could not run. `from` is ignored by
// the trace (the pawn). Game thread.
float ray_hit_uu(void* from, const float start[3], const float dir[3], float maxUu);
// The same line: the actor it meets, and where. Null = nothing within `maxUu`, or no trace.
void* ray_actor(void* from, const float start[3], const float dir[3], float maxUu, float hit[3]);

// `vrcontact probe` (a trace straight ahead from the head, logged at the next frame) | `gun box|line` | `depth on|off` |
// `depth|push|solid on|off` | `head fade|stop|off`. Game thread.
void handle_command(const char* args);

// F10 settings.
void set_depth(bool on);
void set_push(bool on);
bool push_on();
void set_solid_hands(bool on);
bool solid_hands();
// 2026-12-15: the held gun's whole box stops at walls, not only the line to its muzzle (F10 "Whole gun collides").
void set_whole_gun(bool on);
bool whole_gun();
void set_head_mode(int mode);   // 0 the view fades, 1 the head stops, 2 nothing
int head_mode();
// How far past a gun's measured muzzle its collision reaches, UU (negative: short of it). F10 "Weapon reach".
void set_tip_trim(float uu);
float tip_trim();
void set_push_strength(float s);
float push_strength();

} // namespace bvr::b1r::hand_contact
