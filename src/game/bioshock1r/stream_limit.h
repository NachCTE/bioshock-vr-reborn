#pragma once

#include "core/hooks/pattern_scan.h"

namespace bvr::b1r::stream_limit {

// The engine refuses to stream a texture larger than its one read buffer, 5.6 MB: a 2048 texture. Enlarges the buffer
// and its checks so that an HD pack's 4096 textures can stream instead of being embedded in the map, where they fill
// the 32-bit address space. Does nothing once the engine has allocated the buffer.
void install(const bvr::pattern_scan::ProcessImage& image);

} // namespace bvr::b1r::stream_limit
