#pragma once
// The thing to use (a pickup, a door, a machine, a hack) is the one the player's EYES are on, not the one the head
// points at. F10 Controls > "Look at things to use them", off by default; it needs a headset that tracks the eyes.
// The rules are in gaze_focus.h, the game's side in docs/bioshock1/engine/world-interaction.md.

#include "game/shared/ue_math.h"

namespace bvr::b1r {
struct FrameContext;
}
namespace bvr::b1r::gaze_pickup {

void set_enabled(bool on);
bool enabled();
// Before the view hook goes in: finds the game's own look-for-something-to-use call. Not there: the option does nothing.
void init(const void* eventPlayerCalcView);
// The end of every view the hook answers. When that call asked (`returnAddress`) and the eyes are tracked, the view it
// gets back is the eyes'; everyone else's, and its own in every other case, stays as it is. Game thread.
// It also has the game choose its ActionTarget (the thing near the middle of the view, which wins over the line) again,
// along the eyes.
void answer_focus_view(const void* returnAddress, const FrameContext& fc, bool gameplay, FVector* loc, FRotator* rot);
// The start of every view the hook answers: true when that choice asked, and the view is filled in already.
bool answer_targets_view(const void* returnAddress, void** viewActor, FVector* loc, FRotator* rot);
// Which way the eyes chose along in the last look; false when the head chose.
bool eyes_chose(float dir[3]);

} // namespace bvr::b1r::gaze_pickup
