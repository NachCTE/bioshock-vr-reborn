#pragma once

#include "core/hooks/pattern_scan.h"

namespace bvr::b2r::loading_layout {

// The loading screens are laid out for 16:9. The engine pillarboxes them on a wider frame but hands them the whole of
// a narrower one, so on the near-square eye render their layout lands off to one side: cut on the left, with the font
// samples beside the stage showing on the right. This letterboxes them instead: a centred 16:9 band of the frame's
// width, black above and below, with the engine's sideways shift and x squeeze for a tall frame undone inside it.
// The render keeps its size. The menus' movie gets the same band, and its SetRes the band's size so it lays itself out
// for it. Before the engine shows its first movie.
void install(const bvr::pattern_scan::ProcessImage& image);

// While the menus are letterboxed, the band's height over the frame's; 0 otherwise. Game thread.
float menus_band();

} // namespace bvr::b2r::loading_layout
