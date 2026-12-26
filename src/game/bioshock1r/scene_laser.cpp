#include "game/bioshock1r/scene_laser.h"

#include "core/gfx/frame_inspector.h"
#include "core/util/log.h"
#include "game/bioshock1r/laser_draw.h"

#include <windows.h>

#include <d3d11.h>
#include <d3dcompiler.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <utility>

namespace bvr::b1r::scene_laser {
namespace {

namespace fi = bvr::frame_inspector;

template <class T> void rel(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

// The game's scene draws keep the local-to-clip rows and the eye, in the draw's own space, in one constant buffer.
constexpr UINT kRowsAt = 40, kEyeAt = 56, kMinBytes = 240; // floats, floats, bytes
constexpr DXGI_FORMAT kSceneFormat = DXGI_FORMAT_R11G11B10_FLOAT;
constexpr float kReachUu = 6000.0f; // past any wall: the depth test ends the beam
constexpr float kGain = 3.0f;       // the scene is HDR here
constexpr float kMinHalfPx = 0.75f; // a far beam does not fall between pixels
constexpr uint64_t kFreshMs = 250;

struct Build {
    unsigned id = 0; // 0 = empty
    float loc[3] = {};
    laser_draw::Segment s;
};
std::mutex g_mutex; // g_ring, g_lastBuild
Build g_ring[16];
unsigned g_lastBuild = 0;

std::atomic<bool> g_on{false};
std::atomic<uint64_t> g_drawMs{0};

// Render thread only.
bool g_matched = false; // g_eye and g_rows are the eye being rendered
Build g_eye;
float g_rows[16];
ID3D11Resource* g_mapped = nullptr; // compared, never used
const float* g_mappedData = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
ID3D11DepthStencilView* g_dsv = nullptr;
UINT g_w = 0, g_h = 0;
unsigned g_matches = 0, g_drawn = 0, g_stale = 0;
uint64_t g_logMs = 0;

const char kHlsl[] = R"(
cbuffer C : register(b0) { float4 row[4]; float4 eye; float4 from[2]; float4 to[2]; float4 colour[2]; float4 k; };
struct V { float4 pos : SV_Position; float across : TEXCOORD0; nointerpolation float3 colour : TEXCOORD1; };
V vs(uint id : SV_VertexID) {
    const float2 corner[6] = {float2(0,-1), float2(0,1), float2(1,1), float2(0,-1), float2(1,1), float2(1,-1)};
    uint n = id / 6;
    float2 c = corner[id % 6];
    float3 p = lerp(from[n].xyz, to[n].xyz, c.x);
    float3 side = normalize(cross(to[n].xyz - from[n].xyz, eye.xyz - p));
    float pixel = 2 * abs(dot(row[3], float4(p, 1))) / (length(row[0].xyz) * k.x); // in world units, at p
    float4 q = float4(p + side * c.y * max(from[n].w, pixel * k.z), 1);
    V o;
    o.pos = float4(dot(q, row[0]), dot(q, row[1]), dot(q, row[2]), dot(q, row[3]));
    o.across = c.y;
    o.colour = colour[n].rgb;
    return o;
}
float4 ps(V i) : SV_Target {
    float r = abs(i.across);
    float a = r < 0.25 ? 1 : pow(saturate(1 - r), 1.5);
    return float4(i.colour * a * k.y, a);
}
)";
struct Constants {
    float rows[16];
    float eye[4];
    float from[2][4], to[2][4], colour[2][4]; // from.w = half the beam's width
    float k[4];                               // target width, gain, least half width in pixels
};
static_assert(sizeof(Constants) % 16 == 0);

enum class Pipeline { None, Ready, Failed };
Pipeline g_pipeline = Pipeline::None;
ID3D11VertexShader* g_vs = nullptr;
ID3D11PixelShader* g_ps = nullptr;
ID3D11Buffer* g_cb = nullptr;
ID3D11BlendState* g_blend = nullptr;
ID3D11RasterizerState* g_raster = nullptr;
ID3D11DepthStencilState* g_depth = nullptr;

ID3DBlob* compile(const char* entry, const char* target) {
    ID3DBlob *code = nullptr, *errors = nullptr;
    const HRESULT hr = D3DCompile(kHlsl, sizeof kHlsl - 1, "scene_laser", nullptr, nullptr, entry, target, 0, 0, &code,
                                  &errors);
    if (FAILED(hr))
        BVR_LOG("[scenelaser] %s: %s", entry, errors ? static_cast<const char*>(errors->GetBufferPointer()) : "?");
    rel(errors);
    return code;
}

bool create_pipeline(ID3D11Device* dev) {
    ID3DBlob *v = compile("vs", "vs_5_0"), *p = compile("ps", "ps_5_0");
    bool ok = v && p && SUCCEEDED(dev->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &g_vs)) &&
              SUCCEEDED(dev->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &g_ps));
    rel(v);
    rel(p);
    const D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE};
    ok = ok && SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &g_cb));
    D3D11_BLEND_DESC bl{};
    bl.RenderTarget[0] = {TRUE,           D3D11_BLEND_ONE,  D3D11_BLEND_INV_SRC_ALPHA,
                          D3D11_BLEND_OP_ADD, D3D11_BLEND_ZERO, D3D11_BLEND_ONE,
                          D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    ok = ok && SUCCEEDED(dev->CreateBlendState(&bl, &g_blend));
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    ok = ok && SUCCEEDED(dev->CreateRasterizerState(&rd, &g_raster));
    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = TRUE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    return ok && SUCCEEDED(dev->CreateDepthStencilState(&dd, &g_depth));
}

// Everything draw() binds, put back when it goes out of scope.
struct SavedState {
    ID3D11DeviceContext* ctx;
    ID3D11RenderTargetView* rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView* dsv = nullptr;
    ID3D11BlendState* blend = nullptr;
    FLOAT blendFactor[4] = {};
    UINT sampleMask = 0, stencilRef = 0;
    ID3D11DepthStencilState* depth = nullptr;
    ID3D11RasterizerState* raster = nullptr;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
    UINT vps = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11InputLayout* layout = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    ID3D11GeometryShader* gs = nullptr;
    ID3D11Buffer *vsCb = nullptr, *psCb = nullptr;
    // The scene's depth can be bound as a texture; binding it as depth would drop it from there.
    ID3D11ShaderResourceView* srv[16] = {};

    explicit SavedState(ID3D11DeviceContext* c) : ctx(c) {
        c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, &dsv);
        c->OMGetBlendState(&blend, blendFactor, &sampleMask);
        c->OMGetDepthStencilState(&depth, &stencilRef);
        c->RSGetState(&raster);
        c->RSGetViewports(&vps, vp);
        c->IAGetPrimitiveTopology(&topology);
        c->IAGetInputLayout(&layout);
        c->VSGetShader(&vs, nullptr, nullptr);
        c->PSGetShader(&ps, nullptr, nullptr);
        c->GSGetShader(&gs, nullptr, nullptr);
        c->VSGetConstantBuffers(0, 1, &vsCb);
        c->PSGetConstantBuffers(0, 1, &psCb);
        c->PSGetShaderResources(0, 16, srv);
    }
    ~SavedState() {
        ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, dsv);
        ctx->OMSetBlendState(blend, blendFactor, sampleMask);
        ctx->OMSetDepthStencilState(depth, stencilRef);
        ctx->RSSetState(raster);
        ctx->RSSetViewports(vps, vp);
        ctx->IASetPrimitiveTopology(topology);
        ctx->IASetInputLayout(layout);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->GSSetShader(gs, nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, &vsCb);
        ctx->PSSetConstantBuffers(0, 1, &psCb);
        ctx->PSSetShaderResources(0, 16, srv);
        for (auto*& v : rtv) rel(v);
        for (auto*& v : srv) rel(v);
        rel(dsv);
        rel(blend);
        rel(depth);
        rel(raster);
        rel(layout);
        rel(vs);
        rel(ps);
        rel(gs);
        rel(vsCb);
        rel(psCb);
    }
    SavedState(const SavedState&) = delete;
    SavedState& operator=(const SavedState&) = delete;
};

// The dots style and the grenade's flight path are not straight beams.
bool straight_beam(const laser_draw::Segment& s, bool second) {
    if (!s.valid) return false;
    return second ? s.laser2 && s.beam2 : s.laser && s.beam && s.arcN < 2;
}

void draw(ID3D11DeviceContext* ctx) {
    const laser_draw::Segment& s = g_eye.s;
    Constants c{};
    UINT beams = 0;
    auto add = [&](const float* origin, const float* dir, const float* rgb) {
        for (int i = 0; i < 3; ++i) {
            c.from[beams][i] = origin[i] + dir[i] * s.nearUu;
            c.to[beams][i] = origin[i] + dir[i] * kReachUu;
            c.colour[beams][i] = rgb[i];
        }
        c.from[beams][3] = s.beamUu * 0.5f;
        ++beams;
    };
    if (straight_beam(s, false)) add(s.origin, s.dir, s.laserRgb);
    if (straight_beam(s, true)) add(s.origin2, s.dir2, s.laser2Rgb);
    if (!beams) return;

    if (g_pipeline == Pipeline::None) {
        ID3D11Device* dev = nullptr;
        ctx->GetDevice(&dev);
        g_pipeline = create_pipeline(dev) ? Pipeline::Ready : Pipeline::Failed;
        rel(dev);
        BVR_LOG("[scenelaser] pipeline %s", g_pipeline == Pipeline::Ready ? "ready" : "FAILED - the XR laser stays");
    }
    if (g_pipeline != Pipeline::Ready) return;

    memcpy(c.rows, g_rows, sizeof g_rows);
    memcpy(c.eye, g_eye.loc, sizeof g_eye.loc);
    c.k[0] = static_cast<float>(g_w);
    c.k[1] = kGain;
    c.k[2] = kMinHalfPx;
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, &c, sizeof c);
    ctx->Unmap(g_cb, 0);

    const SavedState saved(ctx);
    ID3D11ShaderResourceView* const none[16] = {};
    ctx->PSSetShaderResources(0, 16, none);
    ctx->OMSetRenderTargets(1, &g_rtv, g_dsv);
    const D3D11_VIEWPORT vp{0, 0, static_cast<float>(g_w), static_cast<float>(g_h), 0, 1};
    ctx->RSSetViewports(1, &vp);
    ctx->OMSetBlendState(g_blend, nullptr, ~0u);
    ctx->OMSetDepthStencilState(g_depth, 0);
    ctx->RSSetState(g_raster);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(g_vs, nullptr, 0);
    ctx->PSSetShader(g_ps, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, &g_cb);
    ctx->PSSetConstantBuffers(0, 1, &g_cb);
    ctx->Draw(6 * beams, 0);
    ++g_drawn;
    g_drawMs.store(GetTickCount64(), std::memory_order_relaxed);
}

void forget_eye() {
    g_matched = false;
    rel(g_rtv);
    rel(g_dsv);
    g_w = g_h = 0;
}

void on_map(ID3D11DeviceContext*, ID3D11Resource* res, unsigned sub, unsigned type, void* data) {
    g_mapped = nullptr;
    if (!g_on.load(std::memory_order_relaxed) || g_matched || sub || type != D3D11_MAP_WRITE_DISCARD) return;
    D3D11_RESOURCE_DIMENSION dim;
    res->GetType(&dim);
    if (dim != D3D11_RESOURCE_DIMENSION_BUFFER) return;
    D3D11_BUFFER_DESC d;
    static_cast<ID3D11Buffer*>(res)->GetDesc(&d);
    if (!(d.BindFlags & D3D11_BIND_CONSTANT_BUFFER) || d.ByteWidth < kMinBytes) return;
    g_mapped = res;
    g_mappedData = static_cast<const float*>(data);
}

// A draw whose eye equals a noted camera is in world space, so its rows are world-to-clip, and that camera says which
// build, and so which eye, is being rendered.
void on_unmap(ID3D11DeviceContext*, ID3D11Resource* res, unsigned) {
    if (!res || res != g_mapped) return;
    g_mapped = nullptr;
    float eye[3], rows[16];
    memcpy(eye, g_mappedData + kEyeAt, sizeof eye);
    std::lock_guard<std::mutex> lk(g_mutex);
    const Build* best = nullptr;
    for (const Build& b : g_ring)
        if (b.id && fabsf(b.loc[0] - eye[0]) < 0.05f && fabsf(b.loc[1] - eye[1]) < 0.05f &&
            fabsf(b.loc[2] - eye[2]) < 0.05f && (!best || b.id > best->id))
            best = &b;
    if (!best) return;
    memcpy(rows, g_mappedData + kRowsAt, sizeof rows);
    const float w2 = rows[12] * rows[12] + rows[13] * rows[13] + rows[14] * rows[14]; // the view direction: unit
    if (!(w2 > 0.98f && w2 < 1.02f)) return;
    g_eye = *best;
    memcpy(g_rows, rows, sizeof rows);
    g_matched = true;
    ++g_matches;
}

void on_reset(ID3D11DeviceContext*) { forget_eye(); }

constexpr fi::ResourceObserver kObserver = [] {
    fi::ResourceObserver o;
    o.on_map = &on_map;
    o.on_unmap = &on_unmap;
    o.on_reset = &on_reset;
    return o;
}();

} // namespace

void note(const float loc[3], const laser_draw::Segment& s) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lk(g_mutex);
    ++g_lastBuild;
    Build& b = g_ring[g_lastBuild % 16];
    b.id = g_lastBuild;
    memcpy(b.loc, loc, sizeof b.loc);
    b.s = s;
}

void on_setrt(ID3D11DeviceContext* ctx) {
    if (!g_on.load(std::memory_order_relaxed)) {
        if (g_rtv) forget_eye();
        return;
    }
    fi::set_resource_observer(&kObserver); // AFW's native repair owns the slot while it runs, and clears it
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    ctx->OMGetRenderTargets(1, &rtv, &dsv);
    ID3D11Resource* res = nullptr;
    ID3D11Texture2D* tex = nullptr;
    if (rtv) rtv->GetResource(&res);
    if (res) res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&tex));
    if (tex) {
        D3D11_TEXTURE2D_DESC d;
        tex->GetDesc(&d);
        if (d.Format == kSceneFormat) {
            if (dsv && d.Width >= g_w) {
                rel(g_rtv);
                rel(g_dsv);
                std::swap(g_rtv, rtv);
                std::swap(g_dsv, dsv);
                g_w = d.Width;
                g_h = d.Height;
            }
        } else if (g_matched && g_rtv && d.Width == g_w && d.Height == g_h) {
            // The first switch to a same-size LDR target is the tone map: the scene is finished.
            unsigned last;
            {
                std::lock_guard<std::mutex> lk(g_mutex);
                last = g_lastBuild;
            }
            // The game thread can be one build ahead; more, and the match is left over from an eye that never got here.
            if (last - g_eye.id <= 1) draw(ctx);
            else ++g_stale;
            forget_eye();
        }
    }
    rel(tex);
    rel(res);
    rel(rtv);
    rel(dsv);
    const uint64_t now = GetTickCount64();
    if (now - g_logMs > 5000) {
        BVR_LOG("[scenelaser] %u eyes matched, %u drawn, %u stale", g_matches, g_drawn, g_stale);
        g_logMs = now;
        g_matches = g_drawn = g_stale = 0;
    }
}

bool draws(const laser_draw::Segment& s, bool second) {
    return g_on.load(std::memory_order_relaxed) && straight_beam(s, second) &&
           GetTickCount64() - g_drawMs.load(std::memory_order_relaxed) < kFreshMs;
}

void command(const char* args) {
    if (!strncmp(args, "on", 2)) g_on = true;
    else if (!strncmp(args, "off", 3)) g_on = false;
    BVR_LOG("[scenelaser] %s | usage: scenelaser on|off", g_on ? "on" : "off");
}

} // namespace bvr::b1r::scene_laser
