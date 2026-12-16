// glb-tests.cpp - host tests for src/core/gfx/glb, the controller models' reader.
// Run `.\tools\host-test.ps1 glb`. An argument is a .glb file to read as well.
//
// What has to hold:
//   mesh    - positions, normalised uvs and u16 indices arrive; a missing normal is zero
//   nodes   - a child's world matrix is the parent's times its own; nodes outside the scene are not drawn
//   refusal - a damaged file, an index outside its mesh and a required extension are refused, never read past the end
#include "core/gfx/glb.cpp"

#include <cmath>
#include <cstdio>

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s\n", what);
    }
}

static std::vector<uint8_t> file(std::string json, const std::vector<uint8_t>& bin) {
    while (json.size() % 4) json += ' ';
    std::vector<uint8_t> f;
    auto u32 = [&f](uint32_t v) {
        for (int i = 0; i < 4; ++i) f.push_back(static_cast<uint8_t>(v >> (8 * i)));
    };
    u32(0x46546C67), u32(2), u32(static_cast<uint32_t>(28 + json.size() + bin.size()));
    u32(static_cast<uint32_t>(json.size())), u32(0x4E4F534A);
    f.insert(f.end(), json.begin(), json.end());
    u32(static_cast<uint32_t>(bin.size())), u32(0x004E4942);
    f.insert(f.end(), bin.begin(), bin.end());
    return f;
}

static std::string replace(std::string s, const std::string& a, const std::string& b) {
    const size_t at = s.find(a);
    return at == std::string::npos ? s : s.replace(at, a.size(), b);
}

int main(int argc, char** argv) {
    using namespace bvr::glb;
    // Three corners (36 bytes), their u16 uvs (12), three u16 indices (6) and 2 of padding.
    std::vector<uint8_t> bin(56, 0);
    const float corners[9] = {0, 0, 0, 1, 0, 0, 0, 2, 0};
    const uint16_t uvs[6] = {0, 0, 65535, 0, 0, 65535}, idx[3] = {2, 1, 0};
    memcpy(bin.data(), corners, 36);
    memcpy(bin.data() + 36, uvs, 12);
    memcpy(bin.data() + 48, idx, 6);
    const std::string json =
        R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[1]}],
        "nodes":[{"name":"child \"a\"","mesh":0,"translation":[0,0,1]},
                 {"name":"root","children":[0],"rotation":[0,0.70710678,0,0.70710678],"scale":[2,2,2]},
                 {"name":"stray","mesh":0}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2,"material":0}]}],
        "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,1,1],"baseColorTexture":{"index":0}}}],
        "textures":[{"source":0}],"images":[{"bufferView":1,"mimeType":"image/png"}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
                     {"bufferView":1,"componentType":5123,"normalized":true,"count":3,"type":"VEC2"},
                     {"bufferView":2,"componentType":5123,"count":3,"type":"SCALAR"}],
        "bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":12},
                       {"buffer":0,"byteOffset":48,"byteLength":6}],"buffers":[{"byteLength":56}]})";
    Model m;
    std::string error;
    const std::vector<uint8_t> good = file(json, bin);
    check(parse(good.data(), good.size(), m, error), "a small file reads");
    check(m.vertices.size() == 3 && m.primitives.size() == 1, "one mesh, the stray node's is left out");
    if (m.vertices.size() == 3 && m.primitives.size() == 1) {
        check(m.vertices[2].pos[1] == 2.0f && m.vertices[1].uv[0] == 1.0f && m.vertices[0].normal[2] == 0.0f, "the corners");
        check(m.indices.size() == 3 && m.indices[0] == 2 && m.indices[2] == 0, "the indices");
        check(m.primitives[0].color[1] == 0.25f && m.primitives[0].image == 0 && m.images[0].size() == 12, "the material");
        check(m.nodes[0].parent == 1 && m.nodes[1].parent == -1 && m.nodes[0].name == "child \"a\"", "the nodes");
        float world[16];
        multiply(m.nodes[1].local, m.nodes[0].local, world); // +Z by 1, turned 90 degrees about Y, doubled: +X by 2
        check(fabsf(world[12] - 2.0f) < 1e-5f && fabsf(world[14]) < 1e-5f, "the child's place in the world");
    }

    for (size_t n = 0; n < good.size(); ++n) { // cut anywhere: refused or read, never past the end
        const std::vector<uint8_t> cut(good.begin(), good.begin() + n);
        if (parse(cut.data(), cut.size(), m, error)) check(false, "a cut file is refused");
    }
    auto refused = [&](const std::string& a, const std::string& b, const char* what) {
        const std::vector<uint8_t> f = file(replace(json, a, b), bin);
        check(!parse(f.data(), f.size(), m, error), what);
    };
    refused("\"byteLength\":36", "\"byteLength\":35", "positions past their view are refused");
    refused("\"byteLength\":6}", "\"byteLength\":600}", "a view past the buffer is refused");
    refused("\"scene\":0", "\"extensionsRequired\":[\"KHR_draco_mesh_compression\"]", "a required extension is refused");
    std::vector<uint8_t> wild = bin;
    wild[48] = 9;
    const std::vector<uint8_t> f = file(json, wild);
    check(!parse(f.data(), f.size(), m, error), "an index outside the mesh is refused");
    const std::vector<uint8_t> loop = file(replace(json, "\"mesh\":0,\"translation\"", "\"mesh\":0,\"children\":[1],\"translation\""), bin);
    check(parse(loop.data(), loop.size(), m, error), "a node loop ends");

    if (argc > 1) {
        FILE* in = nullptr;
        if (fopen_s(&in, argv[1], "rb") == 0 && in) {
            std::vector<uint8_t> bytes;
            uint8_t buffer[65536];
            for (size_t n; (n = fread(buffer, 1, sizeof buffer, in)) > 0;) bytes.insert(bytes.end(), buffer, buffer + n);
            fclose(in);
            const bool ok = parse(bytes.data(), bytes.size(), m, error);
            printf("%s: %s, %zu vertices, %zu meshes, %zu nodes, %zu images\n", argv[1], ok ? "read" : error.c_str(),
                   m.vertices.size(), m.primitives.size(), m.nodes.size(), m.images.size());
        }
    }
    printf("glb: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
