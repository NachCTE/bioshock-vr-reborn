#pragma once
#include "core/hooks/pattern_scan.h"

// Keeps the loading screen's thread from deleting the Flash renderer's textures while the game thread loads a movie:
// the game does both without a lock and can crash while a save loads.
namespace bvr::b1r::swf_purge {

bool install(const bvr::pattern_scan::ProcessImage& image);

} // namespace bvr::b1r::swf_purge
