// See laser_draw.h.
#include "game/bioshock1r/laser_draw.h"

#include "core/util/log.h"
#include "game/bioshock1r/temporal_gpu.h"

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace bvr::b1r::laser_draw {
namespace {

template <class T> void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }

constexpr int kMaxDots = 16;

// One quad per dot from SV_VertexID; the pixel shader draws a soft disc - the laser's dots and
// the reticle alike, as the XR quads draw both from one texture. Premultiplied output.
const char* kShader = R"(
cbuffer C : register(b0) {
    float4 dots[16];   // xy centre (NDC), zw radius (NDC) - for a reticle, the radius WITH its rim
    float4 style[16];  // x: 0 a laser dot, 1 a reticle; y: the coloured disc's share of the radius
    float4 color;      // the laser: rgb, a = opacity
    float4 reticle;    // the reticle's fill: rgb, a = opacity
    float4 rim;        // the reticle's rim: rgb, a = opacity, of its reticle's
    float4 reticle2;   // 2026-12-11: the second reticle's fill (style.x 2)
    float4 color2;     // 2026-12-11: the second laser (style.x 3)
    float4 screen;     // 2026-12-15: the image's width and height in pixels (the beams)
    // 2026-12-28 (#141): each item's view depth (uu) - x a dot's, or a beam's first end, y a beam's second end
    float4 vz[16];
    float4 cLoc, cFwd, cRight, cUp;   // the image's camera: xyz; cLoc.w tanH, cFwd.w tanV
    float4 dLoc, dFwd, dRight, dUp;   // the depth's camera: xyz; dLoc.w tanH, dFwd.w tanV, dRight.w/dUp.w its size
    float4 depthOn;                   // x: 1 = hide what the scene's depth puts behind a surface
};
Texture2D<float> linZ : register(t0);
// The position is written with w = the view depth, so the world point interpolates correctly across a beam.
struct V { float4 pos : SV_Position; float2 uv : TEXCOORD0; nointerpolation float2 st : TEXCOORD1;
           float3 world : TEXCOORD2; };
V finish(V o, float2 ndc, float z) {
    o.world = cLoc.xyz + z * (cFwd.xyz + ndc.x * cLoc.w * cRight.xyz + ndc.y * cFwd.w * cUp.xyz);
    o.pos = float4(ndc * z, 0, z);
    return o;
}
V vs(uint id : SV_VertexID) {
    const float2 corner[6] = {float2(-1, -1), float2(-1, 1), float2(1, 1),
                              float2(-1, -1), float2(1, 1), float2(1, -1)};
    uint d = id / 6;
    float2 k = corner[id % 6];
    V o;
    o.st = style[d].xy;
    if (style[d].x > 3.5f) {
        // 2026-12-15, a beam (style.x 4 the first laser, 5 the second): dots.xy and dots.zw are its two ends (NDC),
        // style.y and style.z their half-widths in pixels. k.x picks the end, k.y the side.
        float2 h = screen.xy * 0.5f;
        float2 a = dots[d].xy * h, b = dots[d].zw * h;
        float2 ab = b - a;
        float2 dir = dot(ab, ab) > 1e-6f ? normalize(ab) : float2(1, 0);
        float2 p = (k.x < 0 ? a : b) + float2(-dir.y, dir.x) * k.y * (k.x < 0 ? style[d].y : style[d].z);
        o.uv = float2(0, k.y);
        return finish(o, p / h, k.x < 0 ? vz[d].x : vz[d].y);
    }
    o.uv = k;
    return finish(o, dots[d].xy + k * dots[d].zw, vz[d].x);
}
float4 ps(V i) : SV_Target {
    // 2026-12-28 (#141): in the world, as the guns are - a pixel the scene's depth puts behind a surface (a wall, the gun
    // in front of it) is not drawn. A little slack keeps the end that sits ON the surface, and the reticle there.
    if (depthOn.x > 0.5f) {
        float3 v = i.world - dLoc.xyz;
        float z = dot(v, dFwd.xyz);
        if (z > 1.0f) {
            float x = dot(v, dRight.xyz) / (z * dLoc.w), y = dot(v, dUp.xyz) / (z * dFwd.w);
            if (abs(x) < 1.0f && abs(y) < 1.0f) {
                int2 px = int2(min((x * 0.5f + 0.5f) * dRight.w, dRight.w - 1.0f),
                               min((0.5f - y * 0.5f) * dUp.w, dUp.w - 1.0f));
                float sz = linZ.Load(int3(px, 0));
                if (sz > 0.0f && z > sz * 1.03f + 2.0f) discard;
            }
        }
    }
    float r = length(i.uv);
    if (i.st.x > 0.5f && i.st.x < 2.5f) {
        // 2026-10-25, the reticle as BO3 Zombies VR's aim aid draws it: a solid disc on a dark rim, edges
        // softened over a few percent so it does not shimmer.
        float fill = 1.0f - smoothstep(i.st.y - 0.06f, i.st.y, r);
        float ring = 1.0f - smoothstep(0.94f, 1.0f, r);
        float4 f = i.st.x > 1.5f ? reticle2 : reticle;
        float a = lerp(ring * rim.a * f.a, f.a, fill);
        float3 c = lerp(rim.rgb, f.rgb, fill);
        return float4(c * a, a);
    }
    // The XR laser's own dot (openxr_runtime.cpp create_laser): a solid core to a quarter of
    // the radius, then (1 - r)^1.5, so the two lasers read the same size.
    // A beam takes the same profile across its width (uv.x is 0 there).
    float a = r >= 1.0f ? 0.0f : (r < 0.25f ? 1.0f : pow(1.0f - r, 1.5f));
    float4 lc = (i.st.x > 2.5f && i.st.x < 3.5f) || i.st.x > 4.5f ? color2 : color;
    a *= lc.a;
    return float4(lc.rgb * a, a);
}
)";

struct alignas(16) CB {
    float dots[kMaxDots][4];
    float style[kMaxDots][4];
    float color[4];
    float reticle[4];
    float rim[4];
    float reticle2[4];
    float color2[4];
    float screen[4];
    float vz[kMaxDots][4];
    float cLoc[4], cFwd[4], cRight[4], cUp[4];
    float dLoc[4], dFwd[4], dRight[4], dUp[4];
    float depthOn[4];
};

// ---- 2026-10-25: the dynamic reticle distance (measure) ---------------------------------------------------------
// One thread per reticle marches its ray through the eye's linear view depth: geometric steps from the near end to
// the far end, the first step at or behind the scene's surface refined by bisection. The viewmodel (hands mask) is
// looked through. Out: the distance along the ray (uu), 0 nothing hit within the range, -1 not measurable here
// (the ray left this image, or no ray).
const char* kMeasureShader = R"(
cbuffer M : register(b0) {
    float4 camLoc;   // xyz, w tanH
    float4 camFwd;   // xyz, w tanV
    float4 camRight; // xyz, w image width
    float4 camUp;    // xyz, w image height
    float4 o0, d0;   // reticle 0: origin (w 1 = valid), direction
    float4 o1, d1;   // reticle 1
    float4 range;    // x near (uu), y far (uu), z steps
};
Texture2D<float> linZ : register(t0);
Texture2D<float> handsMask : register(t1);
RWTexture2D<float> outD : register(u0);

// -1 off the image or in front of the camera; 0 nothing to compare (sky, the viewmodel); else 1 = at or behind
// the surface, 2 = in front of it.
int test(float3 p) {
    float3 v = p - camLoc.xyz;
    float z = dot(v, camFwd.xyz);
    if (z < 1.0f) return -1;
    float x = dot(v, camRight.xyz) / (z * camLoc.w), y = dot(v, camUp.xyz) / (z * camFwd.w);
    if (abs(x) > 1.0f || abs(y) > 1.0f) return -1;
    int2 px = int2(min((x * 0.5f + 0.5f) * camRight.w, camRight.w - 1.0f), min((0.5f - y * 0.5f) * camUp.w, camUp.w - 1.0f));
    float sz = linZ.Load(int3(px, 0));
    if (sz <= 0.0f || handsMask.Load(int3(px, 0)) > 0.5f) return 0;
    return z >= sz ? 1 : 2;
}
float march(float3 o, float3 d) {
    float n = range.x, f = range.y;
    int steps = (int)range.z;
    float prev = n;
    bool seen = false;
    for (int k = 0; k < steps; ++k) {
        float s = n * pow(f / n, k / (float)(steps - 1));
        int t = test(o + d * s);
        if (t == -1) return seen ? 0.0f : -1.0f;
        seen = true;
        if (t == 1) {
            float a = prev, b = s;
            for (int i = 0; i < 6; ++i) {
                float m = 0.5f * (a + b);
                if (test(o + d * m) == 1) b = m; else a = m;
            }
            return b;
        }
        prev = s;
    }
    return 0.0f;
}
[numthreads(2, 1, 1)]
void cs(uint3 id : SV_DispatchThreadID) {
    float4 o = id.x == 0 ? o0 : o1;
    float4 d = id.x == 0 ? d0 : d1;
    outD[uint2(id.x, 0)] = o.w > 0.5f ? march(o.xyz, d.xyz) : -1.0f;
}
)";

struct alignas(16) MCB {
    float camLoc[4], camFwd[4], camRight[4], camUp[4];
    float o0[4], d0[4], o1[4], d1[4];
    float range[4];
};
constexpr float kMarchNearUu = 30.0f;   // 0.3 m: nearer than the muzzle's own reach is the gun
constexpr float kMarchFarUu = 6000.0f;  // 60 m; nothing hit within it = the far end (Darkness II: 40 m, BO3: 200 m)
constexpr int kMarchSteps = 96;
constexpr int kStages = 3;
ID3D11ComputeShader* g_mcs = nullptr;
ID3D11Buffer* g_mcb = nullptr;
ID3D11Texture2D* g_mtex = nullptr;
ID3D11UnorderedAccessView* g_muav = nullptr;
ID3D11Texture2D* g_mstage[kStages] = {};
bool g_mpending[kStages] = {};
int g_mnext = 0;
bool g_mfailed = false;
std::atomic<float> g_hitUu[2] = {-1.0f, -1.0f};
std::atomic<uint64_t> g_hitMs[2] = {0, 0};
uint32_t g_mHits = 0, g_mMisses = 0, g_mOff = 0;
uint64_t g_mLogMs = 0;

bool init_measure(ID3D11Device* dev) {
    if (g_mcs) return true;
    if (g_mfailed) return false;
    ID3DBlob *cb = nullptr, *err = nullptr;
    bool ok = SUCCEEDED(D3DCompile(kMeasureShader, strlen(kMeasureShader), "b1r_reticle_march", nullptr, nullptr, "cs",
                                   "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &cb, &err));
    if (!ok) BVR_LOG("[reticle] march compile: %s", err ? (const char*)err->GetBufferPointer() : "?");
    rel(err);
    ok = ok && SUCCEEDED(dev->CreateComputeShader(cb->GetBufferPointer(), cb->GetBufferSize(), nullptr, &g_mcs));
    rel(cb);
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(MCB);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ok = ok && SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &g_mcb));
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = 2;
    td.Height = 1;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R32_FLOAT;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    ok = ok && SUCCEEDED(dev->CreateTexture2D(&td, nullptr, &g_mtex)) &&
         SUCCEEDED(dev->CreateUnorderedAccessView(g_mtex, nullptr, &g_muav));
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    for (auto*& s : g_mstage) ok = ok && SUCCEEDED(dev->CreateTexture2D(&td, nullptr, &s));
    if (!ok) {
        g_mfailed = true;
        BVR_LOG("[reticle] dynamic distance unavailable: the depth march could not be created - the reticle "
                "stays at its set distance");
        rel(g_mcs); rel(g_mcb); rel(g_muav); rel(g_mtex);
        for (auto*& s : g_mstage) rel(s);
        return false;
    }
    BVR_LOG("[reticle] dynamic distance: the reticle sits where its ray meets the scene (depth march %d steps, "
            "%.1f to %.0f m)", kMarchSteps, kMarchNearUu / 100.0f, kMarchFarUu / 100.0f);
    return true;
}

ID3D11Device* g_dev = nullptr;
ID3D11VertexShader* g_vs = nullptr;
ID3D11PixelShader* g_ps = nullptr;
ID3D11Buffer* g_cb = nullptr;
ID3D11BlendState* g_blend = nullptr;
ID3D11RasterizerState* g_rs = nullptr;
ID3D11DepthStencilState* g_ds = nullptr;
bool g_failed = false;

struct RtvSlot { ID3D11Texture2D* tex = nullptr; ID3D11RenderTargetView* rtv = nullptr; };
RtvSlot g_rtv[8];
int g_rtvNext = 0;

bool init(ID3D11Device* dev) {
    if (g_vs && g_dev == dev) return true;
    if (g_failed) return false;
    release();
    g_dev = dev;
    ID3DBlob *vb = nullptr, *pb = nullptr, *err = nullptr;
    bool ok = SUCCEEDED(D3DCompile(kShader, strlen(kShader), "b1r_laser", nullptr, nullptr, "vs", "vs_5_0",
                                   D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vb, &err));
    if (!ok) BVR_LOG("[laser] vs compile: %s", err ? (const char*)err->GetBufferPointer() : "?");
    rel(err);
    ok = ok && SUCCEEDED(D3DCompile(kShader, strlen(kShader), "b1r_laser", nullptr, nullptr, "ps", "ps_5_0",
                                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &pb, &err));
    if (!ok && err) BVR_LOG("[laser] ps compile: %s", (const char*)err->GetBufferPointer());
    rel(err);
    ok = ok && SUCCEEDED(dev->CreateVertexShader(vb->GetBufferPointer(), vb->GetBufferSize(), nullptr, &g_vs)) &&
         SUCCEEDED(dev->CreatePixelShader(pb->GetBufferPointer(), pb->GetBufferSize(), nullptr, &g_ps));
    rel(vb); rel(pb);
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(CB);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ok = ok && SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &g_cb));
    D3D11_BLEND_DESC bl = {};
    bl.RenderTarget[0].BlendEnable = TRUE;
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ok = ok && SUCCEEDED(dev->CreateBlendState(&bl, &g_blend));
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = FALSE;
    ok = ok && SUCCEEDED(dev->CreateRasterizerState(&rd, &g_rs));
    D3D11_DEPTH_STENCIL_DESC dd = {};
    dd.DepthEnable = FALSE;
    dd.StencilEnable = FALSE;
    ok = ok && SUCCEEDED(dev->CreateDepthStencilState(&dd, &g_ds));
    if (!ok) {
        g_failed = true;
        BVR_LOG("[laser] in-image laser unavailable: pipeline creation failed");
        release();
        return false;
    }
    return true;
}

DXGI_FORMAT typed(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM;
        case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        default: return f;
    }
}

// The eye swapchains are a small ring of images: one view each, made once.
ID3D11RenderTargetView* rtv_for(ID3D11Texture2D* tex) {
    for (const RtvSlot& s : g_rtv)
        if (s.tex == tex) return s.rtv;
    D3D11_TEXTURE2D_DESC d = {};
    tex->GetDesc(&d);
    if (!(d.BindFlags & D3D11_BIND_RENDER_TARGET) || d.SampleDesc.Count != 1) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            BVR_LOG("[laser] eye image cannot be rendered into (bind 0x%X, samples %u) - the XR laser stays",
                    d.BindFlags, d.SampleDesc.Count);
        }
        return nullptr;
    }
    D3D11_RENDER_TARGET_VIEW_DESC v = {};
    v.Format = typed(d.Format);
    v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    ID3D11RenderTargetView* rtv = nullptr;
    if (FAILED(g_dev->CreateRenderTargetView(tex, &v, &rtv))) return nullptr;
    RtvSlot& s = g_rtv[g_rtvNext];
    g_rtvNext = (g_rtvNext + 1) % 8;
    rel(s.rtv);
    s.tex = tex;
    s.rtv = rtv;
    return rtv;
}

// World point -> NDC through `c`; false behind (or too close to) the camera.
bool project(const tgpu::Camera& c, const float p[3], float* x, float* y, float* z) {
    const float v[3] = {p[0] - c.loc[0], p[1] - c.loc[1], p[2] - c.loc[2]};
    *z = v[0] * c.fwd[0] + v[1] * c.fwd[1] + v[2] * c.fwd[2];
    if (*z < 1.0f) return false;
    *x = (v[0] * c.right[0] + v[1] * c.right[1] + v[2] * c.right[2]) / (*z * c.tanH);
    *y = (v[0] * c.up[0] + v[1] * c.up[1] + v[2] * c.up[2]) / (*z * c.tanV);
    return true;
}

// Saves and restores exactly the pipeline state the draw touches.
struct Saved {
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    ID3D11BlendState* blend = nullptr;
    float blendFactor[4] = {};
    UINT sampleMask = 0;
    ID3D11DepthStencilState* ds = nullptr;
    UINT stencilRef = 0;
    ID3D11RasterizerState* rs = nullptr;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
    UINT vpCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_PRIMITIVE_TOPOLOGY topo = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11InputLayout* il = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    ID3D11GeometryShader* gs = nullptr;
    ID3D11Buffer* vcb = nullptr;
    ID3D11Buffer* pcb = nullptr;
    ID3D11ShaderResourceView* psrv = nullptr;
    explicit Saved(ID3D11DeviceContext* c) : ctx(c) {
        ctx->OMGetRenderTargets(1, &rtv, &dsv);
        ctx->OMGetBlendState(&blend, blendFactor, &sampleMask);
        ctx->OMGetDepthStencilState(&ds, &stencilRef);
        ctx->RSGetState(&rs);
        ctx->RSGetViewports(&vpCount, vp);
        ctx->IAGetPrimitiveTopology(&topo);
        ctx->IAGetInputLayout(&il);
        ctx->VSGetShader(&vs, nullptr, nullptr);
        ctx->PSGetShader(&ps, nullptr, nullptr);
        ctx->GSGetShader(&gs, nullptr, nullptr);
        ctx->VSGetConstantBuffers(0, 1, &vcb);
        ctx->PSGetConstantBuffers(0, 1, &pcb);
        ctx->PSGetShaderResources(0, 1, &psrv);
    }
    ~Saved() {
        ctx->OMSetRenderTargets(1, &rtv, dsv);
        ctx->OMSetBlendState(blend, blendFactor, sampleMask);
        ctx->OMSetDepthStencilState(ds, stencilRef);
        ctx->RSSetState(rs);
        ctx->RSSetViewports(vpCount, vp);
        ctx->IASetPrimitiveTopology(topo);
        ctx->IASetInputLayout(il);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->GSSetShader(gs, nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, &vcb);
        ctx->PSSetConstantBuffers(0, 1, &pcb);
        ctx->PSSetShaderResources(0, 1, &psrv);
        rel(psrv);
        rel(rtv); rel(dsv); rel(blend); rel(ds); rel(rs); rel(il); rel(vs); rel(ps); rel(gs); rel(vcb); rel(pcb);
    }
    ID3D11DeviceContext* ctx;
};

// The readback: the oldest staging copy that is ready, without waiting.
void collect(ID3D11DeviceContext* ctx) {
    const uint64_t now = GetTickCount64();
    for (int k = 0; k < kStages; ++k) {
        const int i = (g_mnext + k) % kStages; // oldest first
        if (!g_mpending[i]) continue;
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(g_mstage[i], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) continue;
        float d[2];
        memcpy(d, m.pData, sizeof d);
        ctx->Unmap(g_mstage[i], 0);
        g_mpending[i] = false;
        for (int r = 0; r < 2; ++r) {
            if (d[r] < 0.0f) { ++g_mOff; continue; } // not measurable in this image: keep the last
            if (d[r] > 0.0f) ++g_mHits; else ++g_mMisses;
            g_hitUu[r].store(d[r] > 0.0f ? d[r] : kMarchFarUu, std::memory_order_relaxed);
            g_hitMs[r].store(now, std::memory_order_relaxed);
        }
    }
    if (now - g_mLogMs >= 5000) {
        g_mLogMs = now;
        if (g_mHits || g_mMisses)
            BVR_LOG("[reticle] 5 s: %u measured hits, %u with nothing within %.0f m, %u off the image; now %.2f m",
                    g_mHits, g_mMisses, kMarchFarUu / 100.0f, g_mOff, g_hitUu[0].load() / 100.0f);
        g_mHits = g_mMisses = g_mOff = 0;
    }
}

} // namespace

void measure(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* linearZ, ID3D11ShaderResourceView* handsMask,
             uint32_t w, uint32_t h, const tgpu::Camera& cam, const Segment& s) {
    if (!ctx || !linearZ || !w || !h || !s.valid || (!s.laser && !s.laser2 && !s.reticle && !s.reticle2)) return;
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    if (!dev) return;
    const bool ok = init_measure(dev);
    dev->Release();
    if (!ok) return;
    collect(ctx);
    if (g_mpending[g_mnext]) return; // every copy still in flight: skip this image
    MCB cb = {};
    auto put = [](float* d, const float* v, float w4) { d[0] = v[0]; d[1] = v[1]; d[2] = v[2]; d[3] = w4; };
    put(cb.camLoc, cam.loc, cam.tanH);
    put(cb.camFwd, cam.fwd, cam.tanV);
    put(cb.camRight, cam.right, static_cast<float>(w));
    put(cb.camUp, cam.up, static_cast<float>(h));
    put(cb.o0, s.origin, s.reticle || s.laser ? 1.0f : 0.0f); // the laser stops on the hit too
    put(cb.d0, s.dir, 0.0f);
    put(cb.o1, s.origin2, s.reticle2 || s.laser2 ? 1.0f : 0.0f); // the second laser's dot sits on the hit too
    put(cb.d1, s.dir2, 0.0f);
    cb.range[0] = kMarchNearUu;
    cb.range[1] = kMarchFarUu;
    cb.range[2] = static_cast<float>(kMarchSteps);
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_mcb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, &cb, sizeof cb);
    ctx->Unmap(g_mcb, 0);
    // Save and restore the compute bindings this touches (nothing else in the frame is compute-bound here, but the
    // temporal passes bind their own and expect them unchanged across this call).
    ID3D11ComputeShader* oldCs = nullptr;
    ctx->CSGetShader(&oldCs, nullptr, nullptr);
    ID3D11Buffer* oldCb = nullptr;
    ctx->CSGetConstantBuffers(0, 1, &oldCb);
    ID3D11ShaderResourceView* oldSrv[2] = {};
    ctx->CSGetShaderResources(0, 2, oldSrv);
    ID3D11UnorderedAccessView* oldUav = nullptr;
    ctx->CSGetUnorderedAccessViews(0, 1, &oldUav);
    ID3D11ShaderResourceView* srvs[2] = {linearZ, handsMask};
    ctx->CSSetShader(g_mcs, nullptr, 0);
    ctx->CSSetConstantBuffers(0, 1, &g_mcb);
    ctx->CSSetShaderResources(0, 2, srvs);
    ctx->CSSetUnorderedAccessViews(0, 1, &g_muav, nullptr);
    ctx->Dispatch(1, 1, 1);
    ctx->CSSetShader(oldCs, nullptr, 0);
    ctx->CSSetConstantBuffers(0, 1, &oldCb);
    ctx->CSSetShaderResources(0, 2, oldSrv);
    ctx->CSSetUnorderedAccessViews(0, 1, &oldUav, nullptr);
    rel(oldCs); rel(oldCb); rel(oldSrv[0]); rel(oldSrv[1]); rel(oldUav);
    ctx->CopyResource(g_mstage[g_mnext], g_mtex);
    g_mpending[g_mnext] = true;
    g_mnext = (g_mnext + 1) % kStages;
}

float measured_uu(int i) {
    const int r = i ? 1 : 0;
    if (GetTickCount64() - g_hitMs[r].load(std::memory_order_relaxed) > 250) return -1.0f;
    return g_hitUu[r].load(std::memory_order_relaxed);
}

bool draw(ID3D11DeviceContext* ctx, ID3D11Texture2D* dst, uint32_t w, uint32_t h, const tgpu::Camera& cam,
          const Segment& s, ID3D11ShaderResourceView* linearZ, uint32_t zw, uint32_t zh, const tgpu::Camera* zcam) {
    if (!ctx || !dst || !w || !h || !s.valid || (!s.laser && !s.laser2 && !s.reticle && !s.reticle2)) return false;
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    if (!dev) return false;
    const bool ok = init(dev);
    dev->Release();
    if (!ok) return false;
    ID3D11RenderTargetView* rtv = rtv_for(dst);
    if (!rtv) return false;

    CB cb = {};
    int n = 0;
    auto add_pt = [&](const float* p, float diamDeg, int isReticle) {
        if (n >= kMaxDots) return -1;
        float x, y, z;
        if (!project(cam, p, &x, &y, &z)) return -1;
        const float t = tanf(diamDeg * 0.5f * 3.14159265f / 180.0f);
        float rx = t / cam.tanH, ry = t / cam.tanV, share = 1.0f;
        if (isReticle) {
            // BO3's rim: 1.2 px past the disc (0.8 px on a disc under 3 px), so it reads on any background.
            const float rPx = rx * 0.5f * static_cast<float>(w);
            const float rimPx = rPx < 3.0f ? 0.8f : 1.2f;
            const float outer = (rPx < 1.2f ? 1.2f : rPx) + rimPx;
            share = (outer - rimPx) / outer;
            rx = outer * 2.0f / static_cast<float>(w);
            ry = outer * 2.0f / static_cast<float>(h);
        }
        cb.dots[n][0] = x;
        cb.dots[n][1] = y;
        cb.dots[n][2] = rx;
        cb.dots[n][3] = ry;
        cb.style[n][0] = static_cast<float>(isReticle); // 0 a laser dot, 1 the first reticle, 2 the second
        cb.style[n][1] = share;
        cb.vz[n][0] = z;
        return n++;
    };
    auto add_at = [&](const float* o, const float* d, float distUu, float diamDeg, int isReticle) {
        const float p[3] = {o[0] + d[0] * distUu, o[1] + d[1] * distUu, o[2] + d[2] * distUu};
        return add_pt(p, diamDeg, isReticle);
    };
    // 2026-12-15 (F10 Aim style "Laser beam"): each laser is one continuous beam from its origin to where its ray
    // meets the scene - the depth march (measure()), else the engine's trace (s.hitUu), else the set reach. The beam
    // has a width in the world, so it narrows with distance as a real one does, but never under a pixel or two.
    const float nearUu = s.nearUu > 0.1f ? s.nearUu : 0.1f;
    const float farUu = s.farUu > nearUu * 1.01f ? s.farUu : nearUu * 1.01f;
    auto depth = [&](const float* p) {
        return (p[0] - cam.loc[0]) * cam.fwd[0] + (p[1] - cam.loc[1]) * cam.fwd[1] + (p[2] - cam.loc[2]) * cam.fwd[2];
    };
    auto halfPx = [&](float z) {
        const float px = s.beamUu * 0.5f / (z * cam.tanH) * 0.5f * static_cast<float>(w);
        return px > 0.75f ? px : 0.75f;
    };
    // 2026-12-16: every aid ends where its ray meets the scene - the depth march, else the engine's trace, else the
    // set reach.
    auto end_uu = [&](int r) {
        const float m = measured_uu(r), t = r ? s.hit2Uu : s.hitUu;
        return m > nearUu ? m : t > nearUu ? t : farUu;
    };
    // One beam from point a0 to point b0.
    auto beam_ab = [&](const float* a0, const float* b0, int kind) {
        if (n >= kMaxDots) return;
        float a[3], b[3];
        for (int k = 0; k < 3; ++k) { a[k] = a0[k]; b[k] = b0[k]; }
        // An end behind the camera is clipped to just in front of it.
        const float za = depth(a), zb = depth(b), zMin = 2.0f;
        if (za < zMin && zb < zMin) return;
        if (za < zMin || zb < zMin) {
            const float f = (zMin - za) / (zb - za);
            float* p = za < zMin ? a : b;
            float c[3];
            for (int k = 0; k < 3; ++k) c[k] = a[k] + (b[k] - a[k]) * f;
            for (int k = 0; k < 3; ++k) p[k] = c[k];
        }
        float ax, ay, az, bx, by, bz;
        if (!project(cam, a, &ax, &ay, &az) || !project(cam, b, &bx, &by, &bz)) return;
        cb.dots[n][0] = ax; cb.dots[n][1] = ay; cb.dots[n][2] = bx; cb.dots[n][3] = by;
        cb.style[n][0] = static_cast<float>(kind);
        cb.style[n][1] = halfPx(az);
        cb.style[n][2] = halfPx(bz);
        cb.vz[n][0] = az;
        cb.vz[n][1] = bz;
        ++n;
    };
    auto beam = [&](const float* o, const float* d, int r, int kind) {
        const float endUu = end_uu(r);
        float a[3], b[3];
        for (int k = 0; k < 3; ++k) { a[k] = o[k] + d[k] * nearUu; b[k] = o[k] + d[k] * endUu; }
        beam_ab(a, b, kind);
    };
    const int maxDots = kMaxDots - 3; // three kept: the second ray's one and the two reticles
    const int dots = s.dots < 1 ? 1 : s.dots > maxDots ? maxDots : s.dots;
    // 2026-12-18 (#72): the grenade launcher's flight path. The dots keep their geometric spacing, measured along the
    // path; the beam is the path in maxDots straight pieces.
    const bool arc = s.arcN >= 2;
    const float arcUu = arc ? grenade_arc::length(s.arc, s.arcN) : 0.0f;
    if (arc && s.laser && s.beam) {
        float a[3], b[3];
        grenade_arc::along(s.arc, s.arcN, nearUu, a);
        for (int i = 1; i <= maxDots; ++i) {
            grenade_arc::along(s.arc, s.arcN, nearUu + (arcUu - nearUu) * static_cast<float>(i) / maxDots, b);
            beam_ab(a, b, 4);
            memcpy(a, b, sizeof a);
        }
    } else if (arc && s.laser) {
        const float endUu = arcUu > nearUu * 1.01f ? arcUu : nearUu * 1.01f;
        for (int i = 0; i < dots; ++i) {
            const float t = dots == 1 ? 0.0f : static_cast<float>(i) / static_cast<float>(dots - 1);
            float p[3];
            grenade_arc::along(s.arc, s.arcN, nearUu * powf(endUu / nearUu, t), p);
            add_pt(p, s.dotDeg, 0);
        }
    } else if (s.laser && s.beam) {
        beam(s.origin, s.dir, 0, 4);
    } else if (s.laser) {
        // The dots (F10 Aim style "Laser dots"): geometric spacing to the hit, a beam receding into the distance.
        const float endUu = end_uu(0) > nearUu * 1.01f ? end_uu(0) : nearUu * 1.01f;
        for (int i = 0; i < dots; ++i) {
            const float t = dots == 1 ? 0.0f : static_cast<float>(i) / static_cast<float>(dots - 1);
            add_at(s.origin, s.dir, nearUu * powf(endUu / nearUu, t), s.dotDeg, 0);
        }
    }
    // The second laser's dots style shows its far end only, at the hit: its origin is the palm, well off the eye,
    // and its nearer dots read as stray lights there.
    if (s.laser2 && s.beam2) beam(s.origin2, s.dir2, 1, 5);
    else if (s.laser2) add_at(s.origin2, s.dir2, end_uu(1), s.dotDeg, 3);
    // The reticle is a dot of the slider's diameter, as the XR aim dot (build_aim_dot_layer) is.
    // 2026-10-14: it was a ring at twice that size, which read as a circle, not the dot.
    // 2026-10-25: at the measured hit (measure()) while one is recent, else the set distance.
    if (s.reticle && arc) {
        add_pt(s.arc[s.arcN - 1], s.reticleDeg, 1); // where the grenade lands
    } else if (s.reticle) {
        const float m = s.dynamic ? measured_uu(0) : -1.0f;
        add_at(s.origin, s.dir, m > 0.0f ? m : s.reticleUu, s.reticleDeg, 1);
    }
    if (s.reticle2) {
        const float m = s.dynamic ? measured_uu(1) : -1.0f;
        add_at(s.origin2, s.dir2, m > 0.0f ? m : s.reticle2Uu, s.reticle2Deg, 2);
    }
    if (n == 0) return false;
    cb.color[0] = s.laserRgb[0]; cb.color[1] = s.laserRgb[1]; cb.color[2] = s.laserRgb[2]; cb.color[3] = s.opacity;
    cb.screen[0] = static_cast<float>(w); cb.screen[1] = static_cast<float>(h);
    auto put = [](float* d, const float* v, float w4) { d[0] = v[0]; d[1] = v[1]; d[2] = v[2]; d[3] = w4; };
    put(cb.cLoc, cam.loc, cam.tanH);
    put(cb.cFwd, cam.fwd, cam.tanV);
    put(cb.cRight, cam.right, 0.0f);
    put(cb.cUp, cam.up, 0.0f);
    const bool depthTest = linearZ && zw && zh;
    const tgpu::Camera& dc = zcam ? *zcam : cam;
    put(cb.dLoc, dc.loc, dc.tanH);
    put(cb.dFwd, dc.fwd, dc.tanV);
    put(cb.dRight, dc.right, static_cast<float>(zw));
    put(cb.dUp, dc.up, static_cast<float>(zh));
    cb.depthOn[0] = depthTest ? 1.0f : 0.0f;
    cb.color2[0] = s.laser2Rgb[0]; cb.color2[1] = s.laser2Rgb[1]; cb.color2[2] = s.laser2Rgb[2]; cb.color2[3] = s.opacity2;
    // 2026-10-25: the reticle as BO3 Zombies VR ships its aim aid - white at 90 %, on a dark rim (12, 0, 0) at
    // 150/255 of that.
    cb.reticle[0] = s.reticleRgb[0]; cb.reticle[1] = s.reticleRgb[1]; cb.reticle[2] = s.reticleRgb[2]; cb.reticle[3] = 0.9f * s.opacity;
    cb.reticle2[0] = s.reticle2Rgb[0]; cb.reticle2[1] = s.reticle2Rgb[1]; cb.reticle2[2] = s.reticle2Rgb[2];
    cb.reticle2[3] = 0.9f * s.opacity2;
    cb.rim[0] = 12.0f / 255.0f; cb.rim[1] = 0.0f; cb.rim[2] = 0.0f; cb.rim[3] = 150.0f / 255.0f;

    Saved saved(ctx);
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    memcpy(m.pData, &cb, sizeof cb);
    ctx->Unmap(g_cb, 0);
    D3D11_VIEWPORT vp = {0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f};
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    const float bf[4] = {};
    ctx->OMSetBlendState(g_blend, bf, 0xFFFFFFFF);
    ctx->OMSetDepthStencilState(g_ds, 0);
    ctx->RSSetState(g_rs);
    ctx->RSSetViewports(1, &vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(g_vs, nullptr, 0);
    ctx->PSSetShader(g_ps, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, &g_cb);
    ctx->PSSetConstantBuffers(0, 1, &g_cb);
    ID3D11ShaderResourceView* srv = depthTest ? linearZ : nullptr;
    ctx->PSSetShaderResources(0, 1, &srv);
    ctx->Draw(static_cast<UINT>(n) * 6, 0);
    return true;
}

void release() {
    for (RtvSlot& s : g_rtv) { rel(s.rtv); s.tex = nullptr; }
    rel(g_vs); rel(g_ps); rel(g_cb); rel(g_blend); rel(g_rs); rel(g_ds);
    rel(g_mcs); rel(g_mcb); rel(g_muav); rel(g_mtex);
    for (int i = 0; i < kStages; ++i) { rel(g_mstage[i]); g_mpending[i] = false; }
    g_dev = nullptr;
}

} // namespace bvr::b1r::laser_draw
