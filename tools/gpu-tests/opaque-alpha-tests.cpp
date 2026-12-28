// gpu-test-sources: src/core/gfx/blit.cpp
// opaque_alpha (core/gfx/blit): after an unblended draw whose shader returns alpha 0, such as a film on the HUD capture,
// the pixels it covered are opaque, their colour and the rest of the target are untouched, and the game's shader and
// blend state are back. Control: without the pass the covered pixels keep alpha 0.
#include "gpu_test_util.h"
#include "core/gfx/blit.h"

using namespace gt;

namespace bvr::log {
void write(const char* fmt, ...) {
    va_list a; va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    printf("\n");
}
} // namespace bvr::log

int main() {
    printf("opaque-alpha: a draw without blending covers what is under it\n");
    if (!make_device()) return 1;
    static const char kFilm[] = "float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i & 1 ? 0 : -1, i & 2 ? 1 : -1, 0, 1); }"
                                "float4 ps() : SV_Target { return float4(0.6, 0.4, 0.2, 0); }";
    ID3DBlob *vb = nullptr, *pb = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    if (FAILED(D3DCompile(kFilm, strlen(kFilm), nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vb, nullptr)) ||
        FAILED(D3DCompile(kFilm, strlen(kFilm), nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &pb, nullptr)) ||
        FAILED(dev->CreateVertexShader(vb->GetBufferPointer(), vb->GetBufferSize(), nullptr, &vs)) ||
        FAILED(dev->CreatePixelShader(pb->GetBufferPointer(), pb->GetBufferSize(), nullptr, &ps)))
        return 1;
    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].SrcBlend = bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlend = bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    bd.RenderTarget[0].BlendOp = bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = 7; // the film's own state: colour only
    ID3D11BlendState* film = nullptr;
    dev->CreateBlendState(&bd, &film);
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    ID3D11RasterizerState* rs = nullptr;
    dev->CreateRasterizerState(&rd, &rs);

    const uint32_t N = 8;
    ID3D11Texture2D* t = make_tex(N, N, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET);
    ID3D11RenderTargetView* rtv = nullptr;
    dev->CreateRenderTargetView(t, nullptr, &rtv);
    const float clear[4] = {0, 0, 0, 0};
    ctx->ClearRenderTargetView(rtv, clear);
    D3D11_VIEWPORT vp = {0, 0, (float)N, (float)N, 0, 1};
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(rs);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->VSSetShader(vs, nullptr, 0);
    ctx->PSSetShader(ps, nullptr, 0);
    ctx->OMSetBlendState(film, nullptr, 0xFFFFFFFF);
    ctx->Draw(4, 0); // the left half

    const size_t in = (4 * N + 1) * 4, out = (4 * N + 6) * 4;
    const std::vector<float> before = readback(t);
    check(before[in + 3] == 0.0f, "control: the film alone is see-through", "alpha %.2f", before[in + 3]);
    const bool drew = bvr::blit::opaque_alpha(ctx, 4, 0);
    const std::vector<float> after = readback(t);
    check(drew && after[in + 3] == 1.0f, "the film is opaque", "alpha %.2f", after[in + 3]);
    check(after[in] == before[in] && after[in + 1] == before[in + 1] && after[in + 2] == before[in + 2] && after[in] > 0.5f,
          "its colour stays", "%.2f %.2f %.2f, was %.2f %.2f %.2f", after[in], after[in + 1], after[in + 2], before[in],
          before[in + 1], before[in + 2]);
    check(after[out + 3] == 0.0f, "nothing outside it", "alpha %.2f", after[out + 3]);

    ID3D11PixelShader* psNow = nullptr;
    ID3D11BlendState* blendNow = nullptr;
    FLOAT bf[4];
    UINT mask = 0;
    ctx->PSGetShader(&psNow, nullptr, nullptr);
    ctx->OMGetBlendState(&blendNow, bf, &mask);
    check(psNow == ps && blendNow == film && mask == 0xFFFFFFFF, "the game's state is back", "shader %d, blend %d, mask %X",
          psNow == ps, blendNow == film, mask);
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
