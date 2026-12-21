// BioShock 1: the process's used virtual address space, sampled, with its peak per map.
// The 32-bit game has 4095 MB of address space and peaks near 3.5-3.9 GB on a level load (issue #79).
// The log line says where each load peaks, so loads with and without the VR menu can be compared.
#pragma once

namespace bvr::b1r::mem_probe {

// Starts the sampler thread (every 50 ms). Later calls do nothing.
void start();
// The map has just changed: logs the peak since the last call against the map that was left, then resets it.
void on_map(const wchar_t* map);

} // namespace bvr::b1r::mem_probe
