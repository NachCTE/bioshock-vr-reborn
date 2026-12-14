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
// that goes into a wall or the floor (the line from the head to it is blocked by world geometry) buzzes once.

#include "frame_context.h"

struct ID3D11DeviceContext;

namespace bvr::b1r::hand_contact {

// Render thread, around each game DrawIndexed (temporal.cpp's draw tap).
void before_draw(ID3D11DeviceContext* ctx);
void after_draw(ID3D11DeviceContext* ctx);
// The squeezed range is being widened: the hands' stored depth is already true.
bool depth_on();

// Game thread, once per frame after the frame context is published.
void on_calcview(const FrameContext& ctx);
void on_world_change();

// `vrcontact probe` (a trace straight ahead from the head, logged at the next frame) | `depth on|off` |
// `push on|off`. Game thread.
void handle_command(const char* args);

// F10 settings.
void set_depth(bool on);
void set_push(bool on);
bool push_on();
void set_push_strength(float s);
float push_strength();

} // namespace bvr::b1r::hand_contact
