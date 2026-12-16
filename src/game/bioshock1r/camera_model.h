#pragma once
// The research camera's model, read out of the player's own game files at run time (2026-12-16): nothing of it is in
// the repo or the release. The engine keeps WP_Camera.Pickup only in the maps that place a camera pickup and will not
// load it anywhere else (ENGINE_NOTES "The research camera in the hand"), so the mod reads it itself:
//
// - the mesh: the StaticMesh export WP_Camera.Pickup in ContentBaked\pc\Maps\2-Fisheries.bsm (the package tables,
//   tools\bsmesh\vpackage.py's layout), its vertex, UV and index streams (layout in ENGINE_NOTES);
// - the texture: WP_Camera.Camera_Diffuse's mips 0-4 (2048 to 128, DXT1) in ContentBaked\pc\BulkContent, found
//   through Catalog.bdc.
//
// Positions are in the mesh's own Unreal axes and units (uu).
#include <cstdint>
#include <vector>

namespace bvr::b1r::camera_model {

struct Vertex {
    float pos[3];
    float normal[3];
    float uv[2];
};

struct Model {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<uint8_t> dxt1; // mips 0..mipCount-1, each (size/4)^2 blocks of 8 bytes
    uint32_t texSize = 0;
    uint32_t mipCount = 0;
};

// Reads the camera out of the game folder that holds the running exe (Build\Final). False, with the reason logged,
// when a file or a layout is not what was measured. Any thread; a few hundred ms (the map's tables are read once).
bool load(Model& out);

} // namespace bvr::b1r::camera_model
