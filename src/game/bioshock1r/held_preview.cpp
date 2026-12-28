#include "game/bioshock1r/held_preview.h"

#include "core/gfx/frame_inspector.h"
#include "core/input/xinput_bridge.h"
#include "core/util/log.h"
#include "game/bioshock1r/camera.h"
#include "game/bioshock1r/camera_render.h"
#include "game/bioshock1r/hands.h"
#include "game/bioshock1r/held_preview_math.h"
#include "game/bioshock1r/palette.h"
#include "game/bioshock1r/patterns.h"

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include <atomic>
#include <cstring>
#include <mutex>

namespace bvr::b1r::held_preview {
namespace {

template <class T>
void rel(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

constexpr UINT kTile = 640; // one hand's half of the picture
constexpr UINT kSamples = 4;
constexpr uint64_t kWantedMs = 500;          // drawn this long after the panel last asked
constexpr float kViewmodelMaxDepth = 0.0101f; // the viewmodel's own slice of depth (gun_flip.cpp)
constexpr float kPlasmidReach = 15.0f; // uu from the grip to a plasmid's own mesh on that hand
constexpr UINT kSkinnedStride = 56, kRigidStride = 48;

std::atomic<uint64_t> g_wantedMs{0};
std::atomic<const wchar_t*> g_gunClass{nullptr}; // the engine's name table: lives as long as the game
std::atomic<bool> g_gunHeld{false};
std::mutex g_eyeMutex;
float g_eye[3] = {}; // the head in the game's hands' mesh space

// Render thread from here on.
bool g_failed = false;
ID3D11VertexShader* g_vs = nullptr;
ID3D11PixelShader* g_ps = nullptr;
ID3D11InputLayout* g_ilSkinned = nullptr;
ID3D11InputLayout* g_ilRigid = nullptr;
ID3D11RasterizerState* g_rs = nullptr;
ID3D11DepthStencilState* g_dss = nullptr;
ID3D11Buffer* g_cb = nullptr;
ID3D11Buffer* g_handsCb = nullptr; // this pass's hands draws' constants, one after the other
ID3D11Texture2D* g_color = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
ID3D11DepthStencilView* g_dsv = nullptr;
ID3D11Texture2D* g_resolved = nullptr;
ID3D11ShaderResourceView* g_srv = nullptr;
int g_handsDraws = 0;  // in g_handsCb
bool g_drawn = false; // the picture has something in it since the last picture()
bool g_ever = false;  // g_resolved has a picture
int g_pass = 0;       // eye passes since the last picture(): one is enough

// With a gun and a plasmid at once the hands are drawn twice, each in its own actor's space, and the gun can come before
// the draw it belongs to. So the pass's draws are kept, and drawn into the picture once all of them are known.
constexpr UINT kDrawFloat4s = 15; // what the picture reads of a draw's constants: c10-c13 and the eye, c14
constexpr int kMaxHandsDraws = 2, kMaxDraws = 24;
struct Draw {
    bool hands;
    UINT stride[2], offset[2], ibOffset, indexCount, startIndex;
    int baseVertex;
    DXGI_FORMAT ibFormat;
    ID3D11Buffer* vb[2];
    ID3D11Buffer* ib;
    ID3D11ShaderResourceView* diffuse;
    ID3D11SamplerState* sampler;
};
Draw g_draws[kMaxDraws] = {};
ID3D11Buffer* g_drawCb[kMaxDraws] = {};
int g_drawCount = 0;
void drop_draws() {
    for (int i = 0; i < g_drawCount; ++i) {
        Draw& d = g_draws[i];
        rel(d.vb[0]); rel(d.vb[1]); rel(d.ib); rel(d.diffuse); rel(d.sampler);
    }
    g_drawCount = 0;
}

// The game's constants (docs/bioshock1/engine/held-guns-and-reloads.md, "The hands' pass"): c10-c13 take the draw's own
// space to clip, clip = dot(row, position). Their x, y and w rows are an affine map to the eye's view, scaled by the lens;
// going out through the hands' rows and back in from the draw's cancels the eye and the lens and leaves the hands' space.
// The game's own hands are the hands draw whose eye (c14) is where the head is; the other one is the second hands'.
const char* kHlsl = R"(
cbuffer Draw : register(b0) { float4 d[15]; };
cbuffer Picture : register(b1) { float4 row[4]; float4 mine; float4 other; float4 eye; };
cbuffer Hands : register(b2) { float4 h[30]; };
Texture2D diffuse : register(t0);
SamplerState smp : register(s0);
struct VO { float4 pos : SV_Position; float2 uv : TEXCOORD0; float3 n : TEXCOORD1; float3 p : TEXCOORD2; };
float3 to_hands(int i, float3 e) {
    float3 a = h[i + 10].xyz, b = h[i + 11].xyz, c = h[i + 13].xyz;
    return (cross(b, c) * e.x + cross(c, a) * e.y + cross(a, b) * e.z) / dot(a, cross(b, c));
}
float3 place(int i, float3 p) {
    float4 q = float4(p, 1);
    return to_hands(i, float3(dot(d[10], q) - h[i + 10].w, dot(d[11], q) - h[i + 11].w, dot(d[13], q) - h[i + 13].w));
}
VO vs_main(float3 p : POSITION, float3 n : NORMAL, float2 uv : TEXCOORD0) {
    VO o;
    int i = eye.w > 1 && distance(h[29].xyz, eye.xyz) < distance(h[14].xyz, eye.xyz) ? 15 : 0;
    o.p = place(i, p);
    float3 m = to_hands(i, float3(dot(d[10].xyz, n), dot(d[11].xyz, n), dot(d[13].xyz, n)));
    o.n = float3(dot(row[0].xyz, m), dot(row[1].xyz, m), dot(row[3].xyz, m));
    o.uv = uv;
    float4 q = float4(o.p, 1);
    o.pos = float4(dot(row[0], q), dot(row[1], q), dot(row[2], q), dot(row[3], q));
    // A mesh of its own goes whole to the hand it hangs on. A plasmid's mesh stays where it was when the menu paused the
    // game: once the hand has left it, it is in no picture.
    float away = distance(place(i, 0), mine.xyz);
    if (mine.w == 0 && (away > other.w || away > distance(place(i, 0), other.xyz))) o.pos = float4(0, 0, -1, 1);
    return o;
}
float4 ps_main(VO i) : SV_Target {
    if (mine.w > 0) clip(distance(i.p, other.xyz) - distance(i.p, mine.xyz)); // the hands are one mesh: leave the other out
    float3 n = normalize(i.n);
    float key = saturate(dot(n, normalize(float3(-0.4, 0.7, -0.6)))), fill = saturate(dot(n, normalize(float3(0.8, -0.1, -0.5))));
    float3 lit = diffuse.Sample(smp, i.uv).rgb * (0.45 + 1.1 * key + 0.35 * fill);
    return float4(pow(saturate(lit), 1 / 2.2), 1); // the game's textures read as linear light, the panel shows sRGB
}
)";

struct Constants {
    float row[4][4];
    float mine[4], other[4], eye[4];
};

bool create(ID3D11Device* dev) {
    ID3DBlob *vs = nullptr, *ps = nullptr, *err = nullptr;
    HRESULT hr = D3DCompile(kHlsl, strlen(kHlsl), "held_preview", nullptr, nullptr, "vs_main", "vs_4_0",
                            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, &err);
    rel(err);
    if (SUCCEEDED(hr)) hr = D3DCompile(kHlsl, strlen(kHlsl), "held_preview", nullptr, nullptr, "ps_main", "ps_4_0",
                                       D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps, &err);
    rel(err);
    if (SUCCEEDED(hr)) hr = dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &g_vs);
    if (SUCCEEDED(hr)) hr = dev->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &g_ps);
    for (int rigid = 0; rigid < 2 && SUCCEEDED(hr); ++rigid) {
        const D3D11_INPUT_ELEMENT_DESC il[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, rigid ? 1u : 0u, rigid ? 0u : 48u, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        hr = dev->CreateInputLayout(il, 3, vs->GetBufferPointer(), vs->GetBufferSize(), rigid ? &g_ilRigid : &g_ilSkinned);
    }
    rel(vs);
    rel(ps);

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE; // the left tile's view and a reflected gun turn the faces round
    rd.DepthClipEnable = TRUE;
    rd.MultisampleEnable = TRUE;
    if (SUCCEEDED(hr)) hr = dev->CreateRasterizerState(&rd, &g_rs);
    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = TRUE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (SUCCEEDED(hr)) hr = dev->CreateDepthStencilState(&dd, &g_dss);

    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = sizeof(Constants);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (SUCCEEDED(hr)) hr = dev->CreateBuffer(&bd, nullptr, &g_cb);
    bd.ByteWidth = kDrawFloat4s * 16;
    for (auto*& cb : g_drawCb)
        if (SUCCEEDED(hr)) hr = dev->CreateBuffer(&bd, nullptr, &cb);
    bd.ByteWidth *= kMaxHandsDraws;
    if (SUCCEEDED(hr)) hr = dev->CreateBuffer(&bd, nullptr, &g_handsCb);

    D3D11_TEXTURE2D_DESC td{};
    td.Width = kTile * 2;
    td.Height = kTile;
    td.MipLevels = td.ArraySize = 1;
    td.SampleDesc.Count = kSamples;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (SUCCEEDED(hr)) hr = dev->CreateTexture2D(&td, nullptr, &g_color);
    if (SUCCEEDED(hr)) hr = dev->CreateRenderTargetView(g_color, nullptr, &g_rtv);
    td.Format = DXGI_FORMAT_D32_FLOAT;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ID3D11Texture2D* depth = nullptr;
    if (SUCCEEDED(hr)) hr = dev->CreateTexture2D(&td, nullptr, &depth);
    if (SUCCEEDED(hr)) hr = dev->CreateDepthStencilView(depth, nullptr, &g_dsv);
    rel(depth);
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.SampleDesc.Count = 1;
    if (SUCCEEDED(hr)) hr = dev->CreateTexture2D(&td, nullptr, &g_resolved);
    if (SUCCEEDED(hr)) hr = dev->CreateShaderResourceView(g_resolved, nullptr, &g_srv);
    if (FAILED(hr)) BVR_LOG("[preview] no picture of the hands: 0x%08lX", static_cast<unsigned long>(hr));
    return SUCCEEDED(hr);
}

// What a draw into the picture changes on the game's context, put back at the end of the scope.
struct Saved {
    ID3D11DeviceContext* c;
    ID3D11RenderTargetView* rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView* dsv = nullptr;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
    UINT vpN = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    ID3D11RasterizerState* rs = nullptr;
    ID3D11BlendState* blend = nullptr;
    float factor[4] = {};
    UINT mask = 0;
    ID3D11DepthStencilState* dss = nullptr;
    UINT ref = 0;
    ID3D11InputLayout* il = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    ID3D11Buffer* vcb[3] = {};
    ID3D11Buffer* pcb = nullptr;
    ID3D11Buffer* vb[2] = {};
    UINT stride[2] = {}, offset[2] = {};
    ID3D11Buffer* ib = nullptr;
    DXGI_FORMAT ibFormat = DXGI_FORMAT_UNKNOWN;
    UINT ibOffset = 0;
    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11ShaderResourceView* srv = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    explicit Saved(ID3D11DeviceContext* ctx) : c(ctx) {
        c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, &dsv);
        c->RSGetViewports(&vpN, vp);
        c->RSGetState(&rs);
        c->OMGetBlendState(&blend, factor, &mask);
        c->OMGetDepthStencilState(&dss, &ref);
        c->IAGetInputLayout(&il);
        c->VSGetShader(&vs, nullptr, nullptr);
        c->PSGetShader(&ps, nullptr, nullptr);
        c->VSGetConstantBuffers(0, 3, vcb);
        c->PSGetConstantBuffers(1, 1, &pcb);
        c->IAGetVertexBuffers(0, 2, vb, stride, offset);
        c->IAGetIndexBuffer(&ib, &ibFormat, &ibOffset);
        c->IAGetPrimitiveTopology(&topology);
        c->PSGetShaderResources(0, 1, &srv);
        c->PSGetSamplers(0, 1, &sampler);
    }
    ~Saved() {
        c->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, dsv);
        c->RSSetViewports(vpN, vp);
        c->RSSetState(rs);
        c->OMSetBlendState(blend, factor, mask);
        c->OMSetDepthStencilState(dss, ref);
        c->IASetInputLayout(il);
        c->VSSetShader(vs, nullptr, 0);
        c->PSSetShader(ps, nullptr, 0);
        c->VSSetConstantBuffers(0, 3, vcb);
        c->PSSetConstantBuffers(1, 1, &pcb);
        c->IASetVertexBuffers(0, 2, vb, stride, offset);
        c->IASetIndexBuffer(ib, ibFormat, ibOffset);
        c->IASetPrimitiveTopology(topology);
        c->PSSetShaderResources(0, 1, &srv);
        c->PSSetSamplers(0, 1, &sampler);
        for (auto*& r : rtv) rel(r);
        rel(dsv); rel(rs); rel(blend); rel(dss); rel(il); rel(vs); rel(ps); rel(pcb);
        for (auto*& b : vcb) rel(b);
        rel(vb[0]); rel(vb[1]); rel(ib); rel(srv); rel(sampler);
    }
};

// A draw of the viewmodel that lays down its surface: in its slice of depth, opaque, writing depth. The light passes
// that follow only add to it. 0: not one; else its vertex stride.
UINT surface_draw(ID3D11DeviceContext* ctx) {
    D3D11_VIEWPORT vp{};
    UINT n = 1;
    ctx->RSGetViewports(&n, &vp);
    if (!n || vp.MaxDepth > kViewmodelMaxDepth) return 0;
    ID3D11Buffer* vb = nullptr;
    UINT stride = 0, off = 0;
    ctx->IAGetVertexBuffers(0, 1, &vb, &stride, &off);
    rel(vb);
    if (stride != kSkinnedStride && stride != kRigidStride) return 0;
    ID3D11DepthStencilState* ds = nullptr;
    UINT ref = 0;
    ctx->OMGetDepthStencilState(&ds, &ref);
    D3D11_DEPTH_STENCIL_DESC dd{};
    if (ds) ds->GetDesc(&dd);
    const bool writes = !ds || (dd.DepthEnable && dd.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL);
    rel(ds);
    ID3D11BlendState* bs = nullptr;
    float factor[4];
    UINT mask = 0;
    ctx->OMGetBlendState(&bs, factor, &mask);
    D3D11_BLEND_DESC b{};
    if (bs) bs->GetDesc(&b);
    const bool opaque = !bs || !b.RenderTarget[0].BlendEnable;
    rel(bs);
    return writes && opaque ? stride : 0;
}

// The kept draws, into the picture.
void draw_kept(ID3D11DeviceContext* ctx) {
    mirror::Aff grip[2];
    if (!g_drawCount || !g_handsDraws || !camera_render::grip_frame(true, &grip[0]) ||
        !camera_render::grip_frame(false, &grip[1])) {
        drop_draws();
        return;
    }
    Constants k[2]{};
    bool shown[2];
    const int gunHand = bvr::input::left_handed() ? 0 : 1;
    for (int side = 0; side < 2; ++side) {
        const bool gun = side == gunHand && g_gunHeld.load(std::memory_order_relaxed);
        shown[side] = picture_rows(grip[side], gun ? gun_subject(g_gunClass.load(std::memory_order_relaxed)) : kHand,
                                   View{}, k[side].row);
        memcpy(k[side].mine, grip[side].t, sizeof grip[side].t);
        memcpy(k[side].other, grip[side ^ 1].t, sizeof grip[side].t);
        std::lock_guard<std::mutex> lock(g_eyeMutex);
        memcpy(k[side].eye, g_eye, sizeof g_eye);
        k[side].eye[3] = static_cast<float>(g_handsDraws);
        k[side].other[3] = gun ? 1000.0f : kPlasmidReach; // a gun's drum hangs far from the grip
    }
    bvr::frame_inspector::ScopedSuppress quiet;
    Saved saved(ctx);
    if (!g_drawn) {
        const float clear[4] = {};
        ctx->ClearRenderTargetView(g_rtv, clear);
        ctx->ClearDepthStencilView(g_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
        g_drawn = true;
    }
    ctx->OMSetRenderTargets(1, &g_rtv, g_dsv);
    ctx->OMSetDepthStencilState(g_dss, 0);
    ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    ctx->RSSetState(g_rs);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_vs, nullptr, 0);
    ctx->PSSetShader(g_ps, nullptr, 0);
    ctx->PSSetConstantBuffers(1, 1, &g_cb);
    for (int side = 0; side < 2; ++side) {
        if (!shown[side]) continue;
        const D3D11_VIEWPORT vp{static_cast<float>(side * kTile), 0, static_cast<float>(kTile), static_cast<float>(kTile), 0, 1};
        ctx->RSSetViewports(1, &vp);
        for (int i = 0; i < g_drawCount; ++i) {
            const Draw& d = g_draws[i];
            k[side].mine[3] = d.hands ? 1.0f : 0.0f;
            ctx->UpdateSubresource(g_cb, 0, nullptr, &k[side], 0, 0);
            ID3D11Buffer* cbs[3] = {g_drawCb[i], g_cb, g_handsCb};
            ctx->VSSetConstantBuffers(0, 3, cbs);
            ctx->IASetInputLayout(d.stride[0] == kRigidStride ? g_ilRigid : g_ilSkinned);
            ctx->IASetVertexBuffers(0, 2, d.vb, d.stride, d.offset);
            ctx->IASetIndexBuffer(d.ib, d.ibFormat, d.ibOffset);
            ctx->PSSetShaderResources(0, 1, &d.diffuse);
            ctx->PSSetSamplers(0, 1, &d.sampler);
            ctx->DrawIndexed(d.indexCount, d.startIndex, d.baseVertex);
        }
    }
    drop_draws();
}

} // namespace

void tick() {
    if (GetTickCount64() - g_wantedMs.load(std::memory_order_relaxed) > kWantedMs) return;
    void* gun = nullptr;
    const bool held = hands::current_holdable(&gun) && gun;
    g_gunClass.store(held ? patterns::object_class_name(gun) : nullptr, std::memory_order_relaxed);
    g_gunHeld.store(held, std::memory_order_relaxed);
    float head[3], eye[3];
    int32_t rot[3];
    if (!camera::driven_eye_cam(0, head, rot) || !palette::world_to_hands(head, eye)) return;
    std::lock_guard<std::mutex> lock(g_eyeMutex);
    memcpy(g_eye, eye, sizeof g_eye);
}

void on_clear(ID3D11DeviceContext* ctx, unsigned flags) {
    if ((flags & 3) != 3) return; // an eye's own depth and stencil; the shadow maps clear depth only
    draw_kept(ctx);
    if (g_drawn) ++g_pass;
    g_handsDraws = 0;
}

void before_draw(ID3D11DeviceContext* ctx, unsigned indexCount, unsigned startIndex, int baseVertex) {
    if (g_failed || g_pass || GetTickCount64() - g_wantedMs.load(std::memory_order_relaxed) > kWantedMs) return;
    const UINT stride = surface_draw(ctx);
    const bool hands = indexCount == patterns::kHandsIndexCount;
    if (!stride) {
        if (hands && g_drawCount) draw_kept(ctx); // the light passes have begun: every surface is laid down
        return;
    }
    if (g_drawCount == kMaxDraws) return;
    bvr::frame_inspector::ScopedSuppress quiet;
    if (!g_srv) {
        ID3D11Device* dev = nullptr;
        ctx->GetDevice(&dev);
        g_failed = !dev || !create(dev);
        rel(dev);
        if (g_failed) return;
    }
    ID3D11Buffer* cb = nullptr;
    ctx->VSGetConstantBuffers(0, 1, &cb);
    if (!cb) return;
    const D3D11_BOX head{0, 0, 0, kDrawFloat4s * 16, 1, 1};
    ctx->CopySubresourceRegion(g_drawCb[g_drawCount], 0, 0, 0, 0, cb, 0, &head);
    if (hands && g_handsDraws < kMaxHandsDraws)
        ctx->CopySubresourceRegion(g_handsCb, 0, g_handsDraws++ * kDrawFloat4s * 16, 0, 0, cb, 0, &head);
    rel(cb);
    Draw& d = g_draws[g_drawCount++];
    d.hands = hands;
    d.indexCount = indexCount;
    d.startIndex = startIndex;
    d.baseVertex = baseVertex;
    ctx->IAGetVertexBuffers(0, 2, d.vb, d.stride, d.offset);
    ctx->IAGetIndexBuffer(&d.ib, &d.ibFormat, &d.ibOffset);
    ctx->PSGetShaderResources(0, 1, &d.diffuse);
    ctx->PSGetSamplers(0, 1, &d.sampler);
}

ID3D11ShaderResourceView* picture(ID3D11DeviceContext* ctx) {
    g_wantedMs.store(GetTickCount64(), std::memory_order_relaxed);
    draw_kept(ctx);
    if (g_drawn && g_resolved) {
        ctx->ResolveSubresource(g_resolved, 0, g_color, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
        g_ever = true;
    }
    g_drawn = false;
    g_pass = g_handsDraws = 0;
    return g_ever ? g_srv : nullptr;
}

void release() {
    g_wantedMs.store(0, std::memory_order_relaxed);
    rel(g_vs); rel(g_ps); rel(g_ilSkinned); rel(g_ilRigid); rel(g_rs); rel(g_dss); rel(g_cb); rel(g_handsCb);
    rel(g_color); rel(g_rtv); rel(g_dsv); rel(g_resolved); rel(g_srv);
    drop_draws();
    for (auto*& cb : g_drawCb) rel(cb);
    g_drawn = g_ever = false;
    g_pass = g_handsDraws = 0;
}

} // namespace bvr::b1r::held_preview
