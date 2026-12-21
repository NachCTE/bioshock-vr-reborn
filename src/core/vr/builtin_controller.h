// builtin_controller.h - our own controller model, made in code, for a runtime that offers none (Virtual Desktop's
// VDXR has no XR_EXT_interaction_render_model). An original shape of a handheld tracked controller: a handle, a round
// head with a stick, two face buttons, a menu or system button and a thumbrest, a trigger and a grip button. No file
// and nothing from any vendor's models (docs/decisions/2026-12-21-our-own-controller-model-when-the-runtime-has-none.md).
//
// Metres, in the OpenXR grip pose's space: the origin in the middle of the handle where the hand closes, -z out of the
// top of the fist, +y up (the thumb's side), +x to the right. The left controller is the right one mirrored.
// Each control is its own node, named as controller_models' preview looks for it: thumbstick, button_a/button_b (right)
// or button_x/button_y (left), menu (left) or system (right), thumbrest, trigger, grip; the shell is "body".
#pragma once

#include "core/gfx/glb.h"

namespace bvr::vr::builtin_controller {

// hand 0 left, 1 right. Pure: no device, no runtime.
glb::Model make(int hand);

} // namespace bvr::vr::builtin_controller
