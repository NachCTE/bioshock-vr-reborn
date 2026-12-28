#include "camera_model.h"
#include "core/util/log.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace bvr::b1r::camera_model {
namespace {

std::wstring game_root() { // <game>\, from <game>\Build\Final\BioshockHD.exe
    wchar_t exe[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return {};
    std::wstring p(exe, n);
    for (int up = 0; up < 3; ++up) {
        const size_t s = p.find_last_of(L'\\');
        if (s == std::wstring::npos) return {};
        p.resize(s);
    }
    return p + L"\\";
}

bool read_at(HANDLE f, uint64_t off, void* dst, size_t bytes) {
    LARGE_INTEGER li;
    li.QuadPart = static_cast<LONGLONG>(off);
    DWORD got = 0;
    return SetFilePointerEx(f, li, nullptr, FILE_BEGIN) && ReadFile(f, dst, static_cast<DWORD>(bytes), &got, nullptr) &&
           got == bytes;
}

struct File {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit File(const std::wstring& path) {
        h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                        nullptr);
    }
    ~File() {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    }
    bool ok() const { return h != INVALID_HANDLE_VALUE; }
    uint64_t size() const {
        LARGE_INTEGER s{};
        return GetFileSizeEx(h, &s) ? static_cast<uint64_t>(s.QuadPart) : 0;
    }
};

// A bounded cursor over a byte buffer; any read past the end sets `bad`.
struct Cur {
    const uint8_t* d;
    size_t n, o = 0;
    bool bad = false;
    uint8_t u8() {
        if (o >= n) { bad = true; return 0; }
        return d[o++];
    }
    uint32_t u32() {
        if (o + 4 > n) { bad = true; o = n; return 0; }
        uint32_t v;
        memcpy(&v, d + o, 4);
        o += 4;
        return v;
    }
    uint64_t u64() {
        const uint64_t lo = u32();
        return lo | static_cast<uint64_t>(u32()) << 32;
    }
    int32_t cidx() { // UE2 compact index
        uint8_t b = u8();
        const bool neg = b & 0x80;
        int32_t v = b & 0x3F;
        if (b & 0x40)
            for (int sh = 6; sh < 32 && !bad; sh += 7) {
                b = u8();
                v |= (b & 0x7F) << sh;
                if (!(b & 0x80)) break;
            }
        return neg ? -v : v;
    }
    void fname(int32_t* idx, uint32_t* num) {
        *idx = cidx();
        *num = u32();
    }
};

// ---- the package (vpackage.py; HAVOK_AND_PACKAGES.md section 1) -------------------------------------------------
struct Export {
    int32_t cls, pkg, name;
    uint32_t num;
    int32_t size, offset;
};

bool find_mesh_export(HANDLE f, uint64_t fileSize, uint64_t* off, uint32_t* size) {
    uint8_t hdr[36];
    if (!read_at(f, 0, hdr, sizeof hdr)) return false;
    uint32_t magic, nc, no, ec, eo, ic, io;
    memcpy(&magic, hdr, 4);
    memcpy(&nc, hdr + 12, 4);
    memcpy(&no, hdr + 16, 4);
    memcpy(&ec, hdr + 20, 4);
    memcpy(&eo, hdr + 24, 4);
    memcpy(&ic, hdr + 28, 4);
    memcpy(&io, hdr + 32, 4);
    if (magic != 0x9E2A83C1u || no >= fileSize || io >= fileSize || eo >= fileSize) {
        BVR_LOG("[cammodel] the map's package summary is not the measured layout");
        return false;
    }
    // Each table is read at its own offset, up to the next one: the cooked maps keep the three back to back at the end of
    // the file, but mods move them apart and out of order (HAVOK_AND_PACKAGES.md section 1).
    std::vector<uint8_t> t;
    auto table = [&](uint32_t at, uint64_t most) {
        uint64_t end = fileSize;
        for (const uint32_t other : {no, io, eo})
            if (other > at) end = (std::min)(end, uint64_t{other});
        t.resize(static_cast<size_t>((std::min)(most, end - at)));
        return read_at(f, at, t.data(), t.size());
    };
    if (!table(no, uint64_t{nc} * 266)) return false; // a name is at most 128 characters
    Cur c{t.data(), t.size()};
    // Names: the three wanted, by index.
    int32_t nWpCamera = -1, nPickup = -1, nStaticMesh = -1, nPackage = -1;
    for (uint32_t i = 0; i < nc && !c.bad; ++i) {
        const int32_t len = c.cidx();
        if (len <= 0 || c.o + static_cast<size_t>(len) * 2 + 8 > c.n) { c.bad = true; break; }
        const wchar_t* s = reinterpret_cast<const wchar_t*>(c.d + c.o);
        auto is = [&](const wchar_t* w) { return wcslen(w) + 1 == static_cast<size_t>(len) && !memcmp(s, w, len * 2 - 2); };
        if (is(L"WP_Camera")) nWpCamera = static_cast<int32_t>(i);
        else if (is(L"Pickup")) nPickup = static_cast<int32_t>(i);
        else if (is(L"StaticMesh")) nStaticMesh = static_cast<int32_t>(i);
        else if (is(L"Package")) nPackage = static_cast<int32_t>(i);
        c.o += static_cast<size_t>(len) * 2 + 8;
    }
    if (c.bad || nWpCamera < 0 || nPickup < 0 || nStaticMesh < 0) {
        BVR_LOG("[cammodel] the map's name table: %s", c.bad ? "not the measured layout" : "no WP_Camera.Pickup");
        return false;
    }
    if (!table(io, uint64_t{ic} * 31)) return false; // an import is at most 31 bytes
    c = Cur{t.data(), t.size()};
    std::vector<int32_t> importName;
    for (uint32_t i = 0; i < ic && !c.bad; ++i) {
        int32_t a;
        uint32_t b;
        c.fname(&a, &b);
        c.fname(&a, &b);
        c.u32();
        c.fname(&a, &b);
        importName.push_back(b == 0 ? a : -1);
    }
    if (c.bad) {
        BVR_LOG("[cammodel] the map's import table is not the measured layout");
        return false;
    }
    if (!table(eo, uint64_t{ec} * 49)) return false; // an export is at most 49 bytes
    c = Cur{t.data(), t.size()};
    std::vector<Export> ex;
    for (uint32_t i = 0; i < ec && !c.bad; ++i) {
        Export e{};
        e.cls = c.cidx();
        c.cidx(); // super
        e.pkg = static_cast<int32_t>(c.u32());
        c.u32();
        c.fname(&e.name, &e.num);
        c.u64(); // flags
        e.size = c.cidx();
        if (e.size > 0) e.offset = c.cidx();
        c.u32();
        ex.push_back(e);
    }
    if (c.bad) {
        BVR_LOG("[cammodel] the map's export table is not the measured layout");
        return false;
    }
    auto class_is = [&](int32_t ref, int32_t name) {
        if (ref < 0) return -ref - 1 < static_cast<int32_t>(importName.size()) && importName[-ref - 1] == name;
        return ref > 0 && ref <= static_cast<int32_t>(ex.size()) && ex[ref - 1].name == name && ex[ref - 1].num == 0;
    };
    for (const Export& e : ex) {
        if (e.name != nPickup || e.num || e.size <= 0 || e.pkg <= 0 || e.pkg > static_cast<int32_t>(ex.size())) continue;
        const Export& outer = ex[e.pkg - 1];
        if (outer.name != nWpCamera || outer.num || outer.pkg != 0 || !class_is(e.cls, nStaticMesh)) continue;
        if (nPackage >= 0 && !class_is(outer.cls, nPackage)) continue;
        *off = static_cast<uint32_t>(e.offset);
        *size = static_cast<uint32_t>(e.size);
        return static_cast<uint64_t>(e.offset) + e.size <= fileSize;
    }
    BVR_LOG("[cammodel] no StaticMesh WP_Camera.Pickup in the map's exports");
    return false;
}

// ---- the StaticMesh export (ENGINE_NOTES "The research camera in the hand") ------------------------------------
// After the properties and bounds: [u8 1] cidx N, N x 48 bytes (position, a 9-float tangent basis whose first row is
// the normal); [u8 1 = stream count] cidx N, N x (u, v); u32; cidx M, M x u16 triangle-list indices. The streams are
// found by that shape: the counts must agree and every index must be a vertex.
bool parse_mesh(const std::vector<uint8_t>& b, Model& out) {
    const size_t scan = b.size() < 4096 ? b.size() : 4096;
    for (size_t o = 0; o < scan; ++o) {
        Cur c{b.data(), b.size(), o};
        const int32_t n = c.cidx();
        if (c.bad || n < 3 || n > 65535 || c.o + static_cast<size_t>(n) * 48 > b.size()) continue;
        const size_t verts = c.o;
        c.o += static_cast<size_t>(n) * 48;
        if (c.u8() != 1 || c.cidx() != n || c.bad || c.o + static_cast<size_t>(n) * 8 > b.size()) continue;
        const size_t uvs = c.o;
        c.o += static_cast<size_t>(n) * 8;
        c.u32();
        const int32_t m = c.cidx();
        if (c.bad || m < 3 || m % 3 || c.o + static_cast<size_t>(m) * 2 > b.size()) continue;
        const uint16_t* idx = reinterpret_cast<const uint16_t*>(b.data() + c.o);
        bool inRange = true;
        for (int32_t i = 0; i < m && inRange; ++i) inRange = idx[i] < n;
        if (!inRange) continue;
        out.vertices.resize(n);
        for (int32_t i = 0; i < n; ++i) {
            const uint8_t* v = b.data() + verts + static_cast<size_t>(i) * 48;
            memcpy(out.vertices[i].pos, v, 12);
            memcpy(out.vertices[i].normal, v + 12, 12);
            memcpy(out.vertices[i].uv, b.data() + uvs + static_cast<size_t>(i) * 8, 8);
        }
        out.indices.assign(idx, idx + m);
        const float* nr = out.vertices[0].normal;
        const float len = sqrtf(nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2]);
        BVR_LOG("[cammodel] the camera's mesh: %d vertices, %d triangles (streams at +%zu; first normal %.2f long)", n,
                m / 3, verts, len);
        return true;
    }
    BVR_LOG("[cammodel] the camera mesh's streams are not the measured layout");
    return false;
}

// ---- the texture, through the bulk catalog ----------------------------------------------------------------------
// Catalog.bdc: per chunk file, its name (cidx length, UTF-16) and its entries; an entry is the texture's name and its
// package's (cidx length, UTF-16 each), u32, u32 offset, u32 size, u32 size, u32.
bool load_texture(const std::wstring& root, Model& out) {
    const std::wstring bulk = root + L"ContentBaked\\pc\\BulkContent\\";
    File cat(bulk + L"Catalog.bdc");
    const uint64_t cs = cat.ok() ? cat.size() : 0;
    if (!cs || cs > (64u << 20)) {
        BVR_LOG("[cammodel] no bulk catalog");
        return false;
    }
    std::vector<uint8_t> d(static_cast<size_t>(cs));
    if (!read_at(cat.h, 0, d.data(), d.size())) return false;
    // The entry: cidx 15, "Camera_Diffuse", cidx 10, "WP_Camera" (lengths with the NUL).
    const wchar_t name[] = L"Camera_Diffuse";
    const wchar_t pkg[] = L"WP_Camera";
    const size_t nameBytes = sizeof name, pkgBytes = sizeof pkg; // with the NUL
    for (size_t i = 1; i + nameBytes + 1 + pkgBytes + 22 <= d.size(); ++i) {
        if (d[i - 1] != 15 || memcmp(d.data() + i, name, nameBytes)) continue;
        const size_t p = i + nameBytes;
        if (d[p] != 10 || memcmp(d.data() + p + 1, pkg, pkgBytes)) continue;
        Cur c{d.data(), d.size(), p + 1 + pkgBytes + 4};
        const uint32_t off = c.u32(), size = c.u32(), size2 = c.u32();
        // The chunk file: the last "BulkChunk....blk" before the entry.
        std::wstring file;
        const wchar_t tag[] = L"BulkChunk";
        for (size_t j = i; j-- > 0 && file.empty();) {
            if (memcmp(d.data() + j, tag, sizeof tag - 2)) continue;
            for (size_t k = j; k + 1 < d.size() && (d[k] || d[k + 1]); k += 2)
                file.push_back(static_cast<wchar_t>(d[k] | d[k + 1] << 8));
        }
        // DXT1 2048 with its mips down to 128 is the measured size; take the chain the size holds exactly.
        uint32_t total = 0, mips = 0;
        for (uint32_t s = 2048; s >= 4 && total < size; s >>= 1, ++mips) total += (s / 4) * (s / 4) * 8;
        if (c.bad || size != size2 || total != size || file.empty()) {
            BVR_LOG("[cammodel] the camera texture's catalog entry is not the measured layout (%u bytes, %S)", size,
                    file.c_str());
            return false;
        }
        File chunk(bulk + file);
        out.dxt1.resize(size);
        if (!chunk.ok() || !read_at(chunk.h, off, out.dxt1.data(), size)) {
            BVR_LOG("[cammodel] could not read the camera texture out of %S", file.c_str());
            out.dxt1.clear();
            return false;
        }
        out.texSize = 2048;
        out.mipCount = mips;
        BVR_LOG("[cammodel] the camera's texture: %S +0x%X, DXT1 2048, %u mips", file.c_str(), off, mips);
        return true;
    }
    BVR_LOG("[cammodel] no Camera_Diffuse in the bulk catalog");
    return false;
}

} // namespace

bool load(Model& out) {
    const uint64_t t0 = GetTickCount64();
    const std::wstring root = game_root();
    File map(root + L"ContentBaked\\pc\\Maps\\2-Fisheries.bsm");
    if (!map.ok()) {
        BVR_LOG("[cammodel] no 2-Fisheries.bsm under %S", root.c_str());
        return false;
    }
    uint64_t off = 0;
    uint32_t size = 0;
    if (!find_mesh_export(map.h, map.size(), &off, &size)) return false;
    std::vector<uint8_t> blob(size);
    if (!read_at(map.h, off, blob.data(), size) || !parse_mesh(blob, out) || !load_texture(root, out)) return false;
    BVR_LOG("[cammodel] the camera read out of the game's files in %llu ms", GetTickCount64() - t0);
    return true;
}

} // namespace bvr::b1r::camera_model
