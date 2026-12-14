// glb.h - a reader for the binary glTF files an OpenXR runtime hands out for the controllers (XR_EXT_render_model):
// triangles, node transforms, the base colour and its picture. No skins, no animations, no glTF extensions.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bvr::glb {

struct Vertex {
    float pos[3];
    float normal[3]; // all zero when the file has none
    float uv[2];
};

struct Primitive {
    uint32_t firstIndex = 0, indexCount = 0;
    int node = -1;
    int image = -1; // into Model::images, -1 = the colour alone
    float color[4] = {1.0f, 1.0f, 1.0f, 1.0f}; // linear
};

struct Node {
    std::string name;
    int parent = -1;
    float local[16]; // column-major, to the parent
};

struct Model {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Primitive> primitives;
    std::vector<Node> nodes;
    std::vector<std::vector<uint8_t>> images; // PNG or JPEG files
};

// False with a reason in `error` when the file is damaged or needs something this reader lacks.
bool parse(const uint8_t* data, size_t size, Model& out, std::string& error);

// Column-major, column vectors: out = a * b. `out` may not alias them.
void multiply(const float a[16], const float b[16], float out[16]);
// A rotation (x, y, z, w), a translation and a scale as a matrix.
void compose(const float q[4], const float t[3], const float s[3], float out[16]);

} // namespace bvr::glb
