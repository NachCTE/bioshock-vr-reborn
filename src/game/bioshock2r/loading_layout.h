#pragma once

#include "core/hooks/pattern_scan.h"

namespace bvr::b2r::loading_layout {

// The loading screens are laid out for 16:9. The engine pillarboxes them on a wider frame but hands them the whole of
// a narrower one, so on the near-square eye render their layout lands off to one side: cut on the left, with the font
// samples beside the stage showing on the right. This letterboxes them instead: a centred 16:9 band of the frame's
// width, black above and below, with the engine's sideways shift and x squeeze for a tall frame undone inside it.
// The render keeps its size. Before the engine shows its first movie.
void install(const bvr::pattern_scan::ProcessImage& image);

} // namespace bvr::b2r::loading_layout
