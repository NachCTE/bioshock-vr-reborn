// camera-model-tests.cpp - host tests for bioshock1r/camera_model, the reader of the research camera's mesh.
// Run `.\tools\host-test.ps1 camera-model`. Arguments are real 2-Fisheries.bsm files to read as well.
//
// What has to hold:
//   cooked  - names, imports and exports back to back at the end of the file: the mesh's export is found
//   gapped  - the same tables with data between the imports and the exports (TFC Installer), or after them
//   moved   - the names written anew after the imports, with data before the exports: any order of the tables reads
//   refusal - a cut table and tables that overlap are refused
#include "game/bioshock1r/camera_model.cpp"

#include <cstdarg>
#include <cstdio>

namespace bvr::log {
void write(const char* f, ...) {
    va_list a;
    va_start(a, f);
    printf("    ");
    vprintf(f, a);
    printf("\n");
    va_end(a);
}
}
using namespace bvr::b1r::camera_model;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s\n", what);
    }
}

struct Bytes {
    std::vector<uint8_t> d;
    void u8(int v) { d.push_back(static_cast<uint8_t>(v)); }
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) u8(v >> (8 * i) & 0xFF); }
    void name(const wchar_t* s) {
        const size_t n = wcslen(s) + 1; // under 64: one cidx byte
        u8(static_cast<int>(n));
        for (size_t i = 0; i < n; ++i) u8(s[i] & 0xFF), u8(s[i] >> 8);
        u32(0), u32(0);
    }
    void fname(int i) { u8(i), u32(0); }
    void exp(int cls, uint32_t pkg, int name, int size, int offset) {
        u8(cls), u8(0), u32(pkg), u32(0), fname(name), u32(0), u32(0), u8(size), u8(offset), u32(0);
    }
};

// The mesh's export says offset 40, size 8. `gap` bytes sit before the exports and `tail` bytes after them.
static bool find(size_t gap, size_t tail, size_t cut, bool overlap, uint64_t* off, uint32_t* size, bool importsFirst = false) {
    Bytes b;
    b.d.resize(64);
    uint32_t no = 0, io = 0;
    for (const bool imports : {importsFirst, !importsFirst}) {
        (imports ? io : no) = static_cast<uint32_t>(b.d.size());
        if (imports) for (int cls : {3, 2}) b.fname(0), b.fname(0), b.u32(0), b.fname(cls); // -1 Package, -2 StaticMesh
        else b.name(L"WP_Camera"), b.name(L"Pickup"), b.name(L"StaticMesh"), b.name(L"Package");
    }
    uint32_t eo = static_cast<uint32_t>(b.d.size() + gap);
    b.d.resize(eo, 0xCC);
    b.exp(0x81, 0, 0, 8, 32);  // WP_Camera, a Package
    b.exp(0x82, 1, 1, 8, 40);  // WP_Camera.Pickup, a StaticMesh
    b.d.resize(b.d.size() + tail, 0xCC);
    b.d.resize(b.d.size() - cut);
    if (overlap) eo = io + 1;
    const uint32_t h[9] = {0x9E2A83C1u, 142 | 56 << 16, 0, 4, no, 2, eo, 2, io};
    memcpy(b.d.data(), h, sizeof h);

    wchar_t dir[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    GetTempFileNameW(dir, L"cam", 0, path);
    HANDLE f = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    DWORD n = 0;
    WriteFile(f, b.d.data(), static_cast<DWORD>(b.d.size()), &n, nullptr);
    const bool ok = find_mesh_export(f, b.d.size(), off, size);
    CloseHandle(f);
    return ok;
}

int main(int argc, char** argv) {
    uint64_t off = 0;
    uint32_t size = 0;
    check(find(0, 0, 0, false, &off, &size) && off == 40 && size == 8, "cooked: the export is found");
    off = size = 0;
    check(find(5000, 0, 0, false, &off, &size) && off == 40 && size == 8, "gapped: data before the exports");
    off = size = 0;
    check(find(5000, 300, 0, false, &off, &size) && off == 40 && size == 8, "gapped: data after the exports too");
    off = size = 0;
    check(find(5000, 0, 0, false, &off, &size, true) && off == 40 && size == 8, "moved: the names after the imports");
    check(!find(0, 0, 6, false, &off, &size), "refusal: the export table is cut");
    check(!find(0, 0, 0, true, &off, &size), "refusal: the exports start inside the imports");
    for (int i = 1; i < argc; ++i) {
        File map(std::wstring(argv[i], argv[i] + strlen(argv[i])));
        Model m;
        std::vector<uint8_t> blob;
        const bool ok = map.ok() && find_mesh_export(map.h, map.size(), &off, &size) &&
                        (blob.resize(size), read_at(map.h, off, blob.data(), size)) && parse_mesh(blob, m);
        printf("%s: %s, export at %llu, %u bytes\n", argv[i], ok ? "read" : "REFUSED", off, size);
        check(ok, "a real map");
    }
    printf("camera-model: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
