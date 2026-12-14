#include "core/gfx/glb.h"

#include <cstdlib>
#include <cstring>
#include <utility>

namespace bvr::glb {
namespace {

// A missing member or a wrong type reads as null, so the code below needs no checks. (The OpenXR loader's jsoncpp is
// built without exceptions: it aborts the process there.)
struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double number = 0.0;
    std::string text;
    std::vector<Json> items;
    std::vector<std::string> keys; // an object's, in step with items

    const Json& operator[](const char* key) const {
        for (size_t i = 0; i < keys.size(); ++i)
            if (keys[i] == key) return items[i];
        return none();
    }
    const Json& at(size_t i) const { return type == Array && i < items.size() ? items[i] : none(); }
    size_t size() const { return type == Array ? items.size() : 0; }
    float real(float fallback) const { return type == Number ? static_cast<float>(number) : fallback; }
    // An index or a size: -1 when it is none.
    int64_t index() const { return type == Number && number >= 0.0 && number < 4294967296.0 ? static_cast<int64_t>(number) : -1; }
    static const Json& none() {
        static const Json n;
        return n;
    }
};

class Parser {
public:
    Parser(const char* p, const char* end) : p_(p), end_(end) {}
    bool parse(Json& out) { return value(out, 0); }

private:
    const char* p_;
    const char* end_;

    void space() {
        while (p_ < end_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')) ++p_;
    }
    bool take(char c) {
        space();
        if (p_ >= end_ || *p_ != c) return false;
        ++p_;
        return true;
    }
    bool word(const char* w) {
        const size_t n = strlen(w);
        if (static_cast<size_t>(end_ - p_) < n || memcmp(p_, w, n) != 0) return false;
        p_ += n;
        return true;
    }
    bool string(std::string& out) {
        if (!take('"')) return false;
        for (; p_ < end_ && *p_ != '"'; ++p_) {
            if (*p_ != '\\') {
                out += *p_;
                continue;
            }
            if (++p_ >= end_) return false;
            switch (*p_) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': // shortcut: anything outside ASCII becomes '?', enough for names we only compare
                    if (end_ - p_ < 5) return false;
                    {
                        const long c = strtol(std::string(p_ + 1, p_ + 5).c_str(), nullptr, 16);
                        out += c > 0 && c < 128 ? static_cast<char>(c) : '?';
                    }
                    p_ += 4;
                    break;
                default: out += *p_; break;
            }
        }
        return p_ < end_ && *p_++ == '"';
    }
    bool value(Json& out, int depth) {
        space();
        if (p_ >= end_ || depth > 32) return false;
        if (*p_ == '{' || *p_ == '[') {
            const bool object = *p_++ == '{';
            const char close = object ? '}' : ']';
            out.type = object ? Json::Object : Json::Array;
            if (take(close)) return true;
            do {
                if (object) {
                    std::string key;
                    if (!string(key) || !take(':')) return false;
                    out.keys.push_back(std::move(key));
                }
                out.items.emplace_back();
                if (!value(out.items.back(), depth + 1)) return false;
            } while (take(','));
            return take(close);
        }
        if (*p_ == '"') {
            out.type = Json::String;
            return string(out.text);
        }
        if (word("null")) return true;
        if (word("true") || word("false")) {
            out.type = Json::Bool;
            return true;
        }
        std::string n; // strtod would read past the end
        while (p_ < end_ && n.size() < 40 && strchr("+-.eE0123456789", *p_)) n += *p_++;
        char* stop = nullptr;
        out.number = strtod(n.c_str(), &stop);
        out.type = Json::Number;
        return !n.empty() && *stop == '\0';
    }
};

struct Accessor {
    const uint8_t* data = nullptr;
    size_t count = 0, stride = 0;
    int64_t type = 0; // 5121 u8, 5123 u16, 5125 u32, 5126 float

    float real(size_t i, int c) const {
        const uint8_t* p = data + i * stride;
        if (type == 5126) {
            float f;
            memcpy(&f, p + c * 4, 4);
            return f;
        }
        if (type == 5123) {
            uint16_t v;
            memcpy(&v, p + c * 2, 2);
            return v / 65535.0f;
        }
        return p[c] / 255.0f;
    }
    uint32_t index(size_t i) const {
        uint32_t v = 0;
        memcpy(&v, data + i * stride, type == 5125 ? 4 : type == 5123 ? 2 : 1);
        return v;
    }
};

struct File {
    Json json;
    const uint8_t* bin = nullptr;
    size_t binSize = 0;

    bool view(int64_t index, size_t offset, size_t need, const uint8_t** out, size_t* stride) const {
        if (index < 0) return false;
        const Json& v = json["bufferViews"].at(static_cast<size_t>(index));
        const int64_t length = v["byteLength"].index(), start = v["byteOffset"].index();
        if (v["buffer"].index() != 0 || length < 0) return false;
        const size_t at = start > 0 ? static_cast<size_t>(start) : 0, n = static_cast<size_t>(length);
        if (at > binSize || n > binSize - at || offset > n || need > n - offset) return false;
        *out = bin + at + offset;
        if (stride && v["byteStride"].index() > 0) *stride = static_cast<size_t>(v["byteStride"].index());
        return true;
    }
    bool accessor(const Json& ref, const char* kind, int comps, Accessor& out) const {
        if (ref.index() < 0) return false;
        const Json& a = json["accessors"].at(static_cast<size_t>(ref.index()));
        out.type = a["componentType"].index();
        const size_t each = out.type == 5126 || out.type == 5125 ? 4 : out.type == 5123 ? 2 : out.type == 5121 ? 1 : 0;
        const int64_t count = a["count"].index(), offset = a["byteOffset"].index();
        if (!each || count <= 0 || count > 4000000 || a["type"].text != kind || a["sparse"].type != Json::Null) return false;
        out.count = static_cast<size_t>(count);
        const size_t element = each * comps, at = offset > 0 ? static_cast<size_t>(offset) : 0;
        out.stride = element;
        const int64_t view_ = a["bufferView"].index();
        if (!view(view_, at, element, &out.data, &out.stride) || out.stride < element || out.stride > 1024) return false;
        return view(view_, at, out.stride * (out.count - 1) + element, &out.data, nullptr);
    }
};

void read_node(const Json& n, Node& out) {
    out.name = n["name"].text;
    const Json& m = n["matrix"];
    if (m.size() == 16) {
        for (int i = 0; i < 16; ++i) out.local[i] = m.at(i).real(0.0f);
        return;
    }
    const Json &r = n["rotation"], &t = n["translation"], &s = n["scale"];
    float q[4], p[3], k[3];
    for (int i = 0; i < 4; ++i) q[i] = r.at(i).real(i == 3 ? 1.0f : 0.0f);
    for (int i = 0; i < 3; ++i) {
        p[i] = t.at(i).real(0.0f);
        k[i] = s.at(i).real(1.0f);
    }
    compose(q, p, k, out.local);
}

bool add_primitive(const File& f, const Json& p, int node, Model& out, std::string& error) {
    const int64_t mode = p["mode"].index();
    if (mode >= 0 && mode != 4) return true; // lines and points: nothing a controller needs
    const Json& a = p["attributes"];
    Accessor pos, normal, uv, idx;
    if (!f.accessor(a["POSITION"], "VEC3", 3, pos) || pos.type != 5126) {
        error = "a mesh has no usable positions";
        return false;
    }
    const bool hasNormal = f.accessor(a["NORMAL"], "VEC3", 3, normal) && normal.type == 5126 && normal.count == pos.count;
    const Json& material = f.json["materials"].at(p["material"].index() < 0 ? SIZE_MAX : static_cast<size_t>(p["material"].index()));
    const Json& pbr = material["pbrMetallicRoughness"];
    const Json& picture = pbr["baseColorTexture"];
    const std::string set = "TEXCOORD_" + std::to_string(picture["texCoord"].index() > 0 ? picture["texCoord"].index() : 0);
    const bool hasUv = f.accessor(a[set.c_str()], "VEC2", 2, uv) && uv.type != 5125 && uv.count == pos.count;

    Primitive prim;
    prim.node = node;
    for (int i = 0; i < 4; ++i) prim.color[i] = pbr["baseColorFactor"].at(i).real(1.0f);
    if (hasUv && picture["index"].index() >= 0) {
        const int64_t image = f.json["textures"].at(static_cast<size_t>(picture["index"].index()))["source"].index();
        if (image >= 0 && static_cast<size_t>(image) < out.images.size()) prim.image = static_cast<int>(image);
    }

    const uint32_t base = static_cast<uint32_t>(out.vertices.size());
    for (size_t i = 0; i < pos.count; ++i) {
        Vertex v{};
        for (int c = 0; c < 3; ++c) v.pos[c] = pos.real(i, c);
        for (int c = 0; hasNormal && c < 3; ++c) v.normal[c] = normal.real(i, c);
        for (int c = 0; hasUv && c < 2; ++c) v.uv[c] = uv.real(i, c);
        out.vertices.push_back(v);
    }
    prim.firstIndex = static_cast<uint32_t>(out.indices.size());
    if (p["indices"].type == Json::Null) {
        for (uint32_t i = 0; i < pos.count; ++i) out.indices.push_back(base + i);
    } else {
        if (!f.accessor(p["indices"], "SCALAR", 1, idx) || idx.type == 5126) {
            error = "a mesh has no usable indices";
            return false;
        }
        for (size_t i = 0; i < idx.count; ++i) {
            const uint32_t v = idx.index(i);
            if (v >= pos.count) {
                error = "an index points outside its mesh";
                return false;
            }
            out.indices.push_back(base + v);
        }
    }
    prim.indexCount = static_cast<uint32_t>(out.indices.size()) - prim.firstIndex;
    out.primitives.push_back(prim);
    return true;
}

} // namespace

void multiply(const float a[16], const float b[16], float out[16]) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            out[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
}

void compose(const float q[4], const float t[3], const float s[3], float out[16]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float m[16] = {(1 - 2 * (y * y + z * z)) * s[0], 2 * (x * y + z * w) * s[0], 2 * (x * z - y * w) * s[0], 0,
                         2 * (x * y - z * w) * s[1], (1 - 2 * (x * x + z * z)) * s[1], 2 * (y * z + x * w) * s[1], 0,
                         2 * (x * z + y * w) * s[2], 2 * (y * z - x * w) * s[2], (1 - 2 * (x * x + y * y)) * s[2], 0,
                         t[0], t[1], t[2], 1};
    memcpy(out, m, sizeof m);
}

bool parse(const uint8_t* data, size_t size, Model& out, std::string& error) {
    out = Model{};
    auto u32 = [data](size_t at) {
        uint32_t v;
        memcpy(&v, data + at, 4);
        return v;
    };
    if (size < 20 || u32(0) != 0x46546C67 || u32(4) != 2) { // "glTF"
        error = "not a binary glTF 2 file";
        return false;
    }
    File f;
    bool hasJson = false;
    for (size_t at = 12; at + 8 <= size;) {
        const size_t length = u32(at);
        const uint32_t type = u32(at + 4);
        at += 8;
        if (length > size - at) break;
        if (type == 0x4E4F534A && !hasJson) { // "JSON"
            const char* text = reinterpret_cast<const char*>(data + at);
            hasJson = Parser(text, text + length).parse(f.json);
        } else if (type == 0x004E4942 && !f.bin) { // "BIN"
            f.bin = data + at;
            f.binSize = length;
        }
        at += length;
    }
    if (!hasJson || !f.bin) {
        error = "the file is damaged";
        return false;
    }
    if (f.json["extensionsRequired"].size()) {
        error = "the file needs " + f.json["extensionsRequired"].at(0).text;
        return false;
    }

    const Json& images = f.json["images"];
    out.images.resize(images.size());
    for (size_t i = 0; i < images.size(); ++i) {
        const int64_t view = images.at(i)["bufferView"].index();
        const uint8_t* bytes = nullptr;
        const int64_t length = view < 0 ? -1 : f.json["bufferViews"].at(static_cast<size_t>(view))["byteLength"].index();
        if (length > 0 && f.view(view, 0, static_cast<size_t>(length), &bytes, nullptr))
            out.images[i].assign(bytes, bytes + length);
    }

    const Json& nodes = f.json["nodes"];
    out.nodes.resize(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) read_node(nodes.at(i), out.nodes[i]);

    // Only what the scene holds, each node once: a file that lists a node twice cannot loop us.
    const int64_t scene = f.json["scene"].index();
    const Json& roots = f.json["scenes"].at(scene < 0 ? 0 : static_cast<size_t>(scene))["nodes"];
    std::vector<size_t> open;
    std::vector<bool> seen(nodes.size(), false);
    auto visit = [&](const Json& list, int parent) {
        for (size_t i = 0; i < list.size(); ++i) {
            const int64_t n = list.at(i).index();
            if (n < 0 || static_cast<size_t>(n) >= nodes.size() || seen[static_cast<size_t>(n)]) continue;
            seen[static_cast<size_t>(n)] = true;
            out.nodes[static_cast<size_t>(n)].parent = parent;
            open.push_back(static_cast<size_t>(n));
        }
    };
    visit(roots, -1);
    while (!open.empty()) {
        const size_t n = open.back();
        open.pop_back();
        visit(nodes.at(n)["children"], static_cast<int>(n));
        const int64_t mesh = nodes.at(n)["mesh"].index();
        if (mesh < 0) continue;
        const Json& prims = f.json["meshes"].at(static_cast<size_t>(mesh))["primitives"];
        for (size_t i = 0; i < prims.size(); ++i)
            if (!add_primitive(f, prims.at(i), static_cast<int>(n), out, error)) return false;
    }
    if (out.primitives.empty()) {
        error = "the file has no meshes";
        return false;
    }
    return true;
}

} // namespace bvr::glb
