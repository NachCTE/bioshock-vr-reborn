// cube-snapshot-tests.cpp - the kept stereo frame drawn into the room behind the flat screen
// (core/gfx/cube_snapshot.cpp), on the software D3D11 device. Run with tools/host-test.ps1 cube-snapshot.
#include "core/gfx/blit.cpp"
#include "core/gfx/cube_snapshot.cpp"

#include <cstdarg>
#include <cstdio>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace bvr::log {
void write(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    std::vprintf(fmt, a);
    va_end(a);
    std::printf("\n");
}
}

namespace {

int g_checks = 0;
int g_failed = 0;

void check(const char* what, int got, int want) {
    ++g_checks;
    if (got >= want - 2 && got <= want + 2) return;
    ++g_failed;
    std::printf("FAIL %s: %d, want %d\n", what, got, want);
}

constexpr UINT kSize = 256; // of the eye images
ID3D11Device* g_dev = nullptr;
ID3D11DeviceContext* g_ctx = nullptr;

template <class T>
ID3D11Texture2D* texture(const std::vector<T>& px, DXGI_FORMAT fmt, UINT bind = D3D11_BIND_SHADER_RESOURCE) {
    D3D11_TEXTURE2D_DESC d{kSize, kSize, 1, 1, fmt, {1, 0}, D3D11_USAGE_DEFAULT, bind, 0, 0};
    D3D11_SUBRESOURCE_DATA init{px.data(), kSize * sizeof(T), 0};
    ID3D11Texture2D* t = nullptr;
    g_dev->CreateTexture2D(&d, &init, &t);
    return t;
}

ID3D11Texture2D* eye(uint32_t rgba) {
    return texture(std::vector<uint32_t>(kSize * kSize, rgba), DXGI_FORMAT_R8G8B8A8_UNORM,
                   D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
}

// Channel `c` of a pixel of `t`.
int pixel(ID3D11Texture2D* t, UINT x, UINT y, int c) {
    D3D11_TEXTURE2D_DESC d{};
    t->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* s = nullptr;
    if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &s))) return -1;
    g_ctx->CopyResource(s, t);
    D3D11_MAPPED_SUBRESOURCE m{};
    int v = -1;
    if (SUCCEEDED(g_ctx->Map(s, 0, D3D11_MAP_READ, 0, &m))) {
        v = static_cast<const uint8_t*>(m.pData)[y * m.RowPitch + x * 4 + c];
        g_ctx->Unmap(s, 0);
    }
    s->Release();
    return v;
}

}

int main() {
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &g_dev,
                                 nullptr, &g_ctx))) {
        std::printf("FAIL no software D3D11 device\n");
        return 1;
    }
    const float ahead[4] = {0, 0, 0, 1};
    bvr::cube_snapshot::splat(g_ctx, eye(0xFF0000FFu), ahead, -1, 1, 1, -1, DXGI_FORMAT_R8G8B8A8_UNORM); // red room
    // The view reaches a tangent of 0.8 each way, the kept frame 0.4: its edge is a quarter in from the view's.
    ID3D11Texture2D* dst = eye(0);
    auto draw = [&](const float q[4], const bvr::cube_snapshot::Held* held) {
        const float none[3] = {0, 0, 0};
        return bvr::cube_snapshot::draw_backdrop(g_ctx, dst, bvr::cube_snapshot::texture(), nullptr, q, -0.8f, 0.8f,
                                                 0.8f, -0.8f, none, held);
    };
    bvr::cube_snapshot::Held held{eye(0x0000FF00u), {0, 0, 0, 1}, 0.4f, 0.4f}; // green, its own alpha 0

    check("no kept frame: drawn", draw(ahead, nullptr), 1);
    check("no kept frame: the room in the middle", pixel(dst, 128, 128, 0), 255);

    check("kept frame: drawn", draw(ahead, &held), 1);
    check("the frame in the middle", pixel(dst, 128, 128, 1), 255);
    check("nothing of the room through it", pixel(dst, 128, 128, 0), 0);
    check("the room left of it, not black", pixel(dst, 30, 128, 0), 255);
    check("the room right of it", pixel(dst, 225, 128, 0), 255);
    check("the room above it", pixel(dst, 128, 30, 0), 255);
    check("the room below it", pixel(dst, 128, 225, 0), 255);
    check("every pixel solid, inside", pixel(dst, 128, 128, 3), 255);
    check("every pixel solid, outside", pixel(dst, 30, 128, 3), 255);
    const int seam = pixel(dst, 70, 128, 0);
    check("no hard line at its edge", seam > 20 && seam < 235, true);

    // The head turned 20 degrees left: the frame stays in the world, so it moves right, 0.364 / 0.8 of half the view.
    const float left[4] = {0, 0.17365f, 0, 0.98481f};
    for (int i = 0; i < 4; ++i) held.q[i] = left[i];
    draw(left, &held);
    check("head turned left: the frame is right of the middle", pixel(dst, 186, 128, 1), 255);
    check("and the room is where it was", pixel(dst, 110, 128, 0), 255);

    std::printf("cube-snapshot: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
