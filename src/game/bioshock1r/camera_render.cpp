#include "camera_render.h"
#include "camera_model.h"
#include "mirror_math.h"
#include "palette.h"
#include "patterns.h"
#include "hud_elements.h"
#include "temporal.h"
#include "core/hooks/d3d11_hook.h"
#include "core/gfx/frame_inspector.h"
#include "core/ui/overlay.h"
#include "core/util/log.h"
#include "core/vr/openxr_runtime.h"

#include <d3d11.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

namespace bvr::b1r::camera_render {
namespace {

template <class T>
void rel(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

// How far a hands draw's eye may be from the head the game thread put in their space (mesh uu): the eyes sit about
// 4 off the head's centre; the second hands' space is moved tens of uu (the simulator: 33).
constexpr float kEyeReachUu = 12.0f;

std::mutex g_camMutex;
Camera g_cam;

// The model, read on a worker thread at init.
camera_model::Model g_model;
std::atomic<int> g_modelState{0}; // 0 loading, 1 ready, -1 failed

// D3D objects, render thread.
bool g_tried = false, g_ready = false;
ID3D11Buffer *g_vb = nullptr, *g_ib = nullptr, *g_cb = nullptr;
ID3D11ShaderResourceView* g_srv = nullptr;
ID3D11SamplerState* g_sampler = nullptr;
ID3D11VertexShader* g_vs = nullptr;
ID3D11PixelShader* g_ps = nullptr;
ID3D11InputLayout* g_il = nullptr;
ID3D11RasterizerState* g_rs = nullptr;
ID3D11BlendState* g_blend = nullptr;
ID3D11DepthStencilState* g_dss[9] = {}; // by D3D11_COMPARISON_FUNC
std::atomic<uint32_t> g_draws{0};
// The screen: its shaders, and this eye's scene before the hands (a copy of the target the hands draw into).
ID3D11VertexShader* g_screenVs = nullptr;
ID3D11PixelShader* g_screenPs = nullptr;
ID3D11SamplerState* g_clamp = nullptr;
ID3D11Texture2D* g_scene = nullptr;
ID3D11ShaderResourceView* g_sceneSrv = nullptr;
D3D11_TEXTURE2D_DESC g_sceneDesc{};
// The picture, our own texture, drawn once a frame from one eye (picture_eye).
constexpr UINT kPicSize = 768;
// The photo for the grading card: the picture once more, as wide as the card's window (the cone is its height).
constexpr UINT kPhotoW = 1024, kPhotoH = 640;
ID3D11Texture2D* g_pic = nullptr;
ID3D11RenderTargetView* g_picRtv = nullptr;
ID3D11ShaderResourceView* g_picSrv = nullptr;
ID3D11VertexShader* g_picVs = nullptr;
ID3D11PixelShader* g_picPs = nullptr;
bool g_picValid = false;
ID3D11Texture2D* g_photo = nullptr;
ID3D11RenderTargetView* g_photoRtv = nullptr;
ID3D11ShaderResourceView* g_photoSrv = nullptr;
std::atomic<bool> g_photoWanted{false}, g_photoValid{false};
bool g_photoDrawn = false;
bool g_hideForeground = false, g_dropDraw = false;
bool g_picPass = false; // this eye's copies are the picture's: drawn at each of its hands draws (the second hands'
                        // draw is culled whole, so whichever draw is the main hands writes it)
uint64_t g_picPresent = ~0ull;
uint32_t g_drawSeq = 0, g_handsSeq = 0;
// Each eye's pass starts with a depth + stencil clear and draws the hands' base pass first (2026-12-16 trace: two
// hands draws right after the clear, then the world, then the hands' additive light passes). Dropping that base
// pass leaves the hands see-through, and with it in place the world is never drawn behind them. So in the picture's
// eye it is set aside right after it was drawn (set_aside), the game draws the world whole, the screen's copy is
// taken before the first light pass, and the base pass goes back over it by depth (put_back).
// The depth right after the base pass holds only the foreground over the clear: copied then, it is the foreground's
// mask. (Not a distance test: hand_contact moves the hands into the world's depth range.)
bool g_eyeArmed = false, g_sawEyeClear = false;
// The foreground mask: the eye's depth right after the foreground's base pass (the first draws after the eye's
// clear, in viewport depth 0..0.01: the hands, a weapon, the camera), copied at the first draw past it on the same
// depth surface. Wanted for the camera screen's picture eye and, while a screen is in the world, every eye: the
// eye image's alpha takes it so the hands draw over that screen (eye_alpha).
bool g_maskPending = false, g_maskFresh = false;
// The fresh eye image needs the hands' mask: a game screen or the F10 panel goes under them.
bool screen_under_hands() { return bvr::overlay::visible() || hud_elements::world_screen_up(); }
void* g_eyeDepthRes = nullptr; // compared only, never dereferenced
uint32_t g_eyeClearSeq = 0;
bool g_wantAside = false, g_aside = false, g_sceneClean = false; // this eye: to set aside, set aside, copied without it
bool g_lit = false, g_litNow = false; // the last eye, and this one: a light pass came, which is what puts the base pass back
ID3D11RenderTargetView* g_baseRtv = nullptr; // the base pass' target and depth, held until the next eye's clear
ID3D11DepthStencilView* g_baseDsv = nullptr;
ID3D11Texture2D* g_base = nullptr; // its colour
ID3D11ShaderResourceView* g_baseSrv = nullptr;
D3D11_TEXTURE2D_DESC g_baseDesc{};
ID3D11PixelShader *g_erasePs = nullptr, *g_putPs = nullptr;
ID3D11VertexShader* g_fullVs = nullptr;
ID3D11Texture2D* g_depth = nullptr;
ID3D11ShaderResourceView* g_depthSrv = nullptr;
D3D11_TEXTURE2D_DESC g_depthDesc{};
// The eye the picture comes from: the first eye pass in an even present interval (one eye a present: always the
// same eye; both eyes a present: every other frame), at most once an interval.
bool picture_eye() {
    const uint64_t pc = bvr::d3d11_hook::present_count();
    return (pc & 1) == 0 && pc != g_picPresent;
}
bool picture_wanted() {
    std::lock_guard<std::mutex> lock(g_camMutex);
    return g_cam.on && (g_cam.screenOn || g_photoWanted.load(std::memory_order_relaxed));
}
bool g_sceneLogged = false;

// The game's constants stay bound at b0: worldViewProj in c10-c13 (rows, dotted with the position), the eye in the
// mesh's space in c14 (the hands' vertex shader, dumped 2026-12-16). Ours at b1: the mesh-to-hands rows, and light.
constexpr UINT kScreenVertices = 64 * (6 + 10) * 6; // vs_screen: segments round, rows across, two triangles each
const char* kHlsl = R"(
cbuffer Game : register(b0) { float4 c[15]; };
cbuffer Cam : register(b1) { float4 m0; float4 m1; float4 m2; float4 k; float4 eye; float4 scr; float4 scrN; float4 eye2; };
// The second hands (gun + plasmid) draw with the same index count in their own space, where the eye sits elsewhere. A
// draw is theirs when its eye is nearer to the head in their space: the two spaces come within a few uu of each other
// as the hands meet. Such a draw's every vertex goes behind the near plane.
bool other_hands() {
    const float3 a = c[14].xyz - eye.xyz, b = c[14].xyz - eye2.xyz;
    return dot(a, a) > eye.w || (eye2.w > 0 && dot(b, b) < dot(a, a));
}
struct VO { float4 pos : SV_Position; float2 uv : TEXCOORD0; float3 n : TEXCOORD1; float3 toEye : TEXCOORD2; };
VO vs_main(float3 p : POSITION, float3 n : NORMAL, float2 uv : TEXCOORD0) {
    VO o;
    float4 q = float4(dot(m0, float4(p, 1)), dot(m1, float4(p, 1)), dot(m2, float4(p, 1)), 1);
    o.pos = float4(dot(q, c[10]), dot(q, c[11]), dot(q, c[12]), dot(q, c[13]));
    o.uv = uv;
    o.n = float3(dot(m0.xyz, n), dot(m1.xyz, n), dot(m2.xyz, n));
    o.toEye = c[14].xyz - q.xyz;
    if (other_hands()) o.pos = float4(0, 0, -1, 1);
    return o;
}
// The screen's picture: drawn once a frame into our own texture, from one eye only, so both eyes show the same
// picture as a real display would (each eye's own made the hands near the lens differ between the eyes). Its pixels
// are the lens rays: each corner's ray, carried into the hands' space and projected far out with the game's own
// rows (only the vertex shader has them at b0); the far point's clip position is linear across the quad.
struct PO { float4 pos : SV_Position; float4 ray : TEXCOORD0; };
PO vs_pic(uint id : SV_VertexID) {
    PO o;
    float2 uv = float2((id & 1) ? 1 : -1, (id & 2) ? -1 : 1); // x right, y up, as on the screen
    o.pos = float4(uv, 0.5, 1);
    float3 d = float3(-uv.x * k.w * scrN.x, -1, uv.y * k.w) * 4000.0; // the lens looks down -Y; the viewer's right is -X
    float4 P = float4(float3(m0.w, m1.w, m2.w) + float3(dot(m0.xyz, d), dot(m1.xyz, d), dot(m2.xyz, d)), 1);
    o.ray = float4(dot(P, c[10]), dot(P, c[11]), dot(P, c[12]), dot(P, c[13]));
    if (other_hands()) o.pos = float4(0, 0, -1, 1);
    return o;
}
Texture2D scene : register(t1);
Texture2D<float> handDepth : register(t2); // the depth after the foreground's base pass: the clear, or a hand
SamplerState clampSmp : register(s1);
bool is_hand(float2 t) { return handDepth.SampleLevel(clampSmp, t, 0) < 0.99999; }
// Past the edge of what the eye sees there is no picture: the scene is folded back there, and the alpha says how far
// out the ray is (0 well inside, 1 past the edge), which blurs it on the screen.
float4 ps_pic(PO i) : SV_Target {
    const float4 cl = i.ray;
    float2 n = cl.xy / max(cl.w, 1e-3 * length(cl.xy) + 1e-6);
    float out_ = cl.w <= 0 ? 1 : saturate((max(abs(n.x), abs(n.y)) - 0.75) / 0.35);
    float2 t = clamp(n, -2.9, 2.9) * float2(0.5, -0.5) + 0.5;
    t = 1 - abs(1 - abs(t)); // folded at both edges
    return float4(scene.SampleLevel(clampSmp, t, 0).rgb, out_);
}
// The foreground's base pass off the eye's target and depth (as the clear left them), and back over the world.
struct AO { float4 col : SV_Target; float z : SV_Depth; };
AO ps_erase(float4 p : SV_Position) {
    clip(handDepth.Load(int3(p.xy, 0)) < 0.99999 ? 1 : -1);
    AO o;
    o.col = 0;
    o.z = 1;
    return o;
}
AO ps_put(float4 p : SV_Position) {
    AO o;
    o.z = handDepth.Load(int3(p.xy, 0));
    clip(o.z < 0.99999 ? 1 : -1);
    o.col = scene.Load(int3(p.xy, 0));
    return o;
}
// The photo in the grading card's window, under what the card draws over it: a sepia print. The scene is from before
// the game's tone map; the curve stands in for it (a little brighter than the game's own image, measured on VRTest).
Texture2D photo : register(t3);
struct CO { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
CO vs_card(uint id : SV_VertexID) {
    CO o;
    o.uv = float2(id & 1, id >> 1);
    o.pos = float4(o.uv.x * 2 - 1, 1 - o.uv.y * 2, 0.5, 1);
    return o;
}
float4 ps_card(CO i) : SV_Target {
    float l = dot(photo.SampleLevel(clampSmp, i.uv, 0).rgb, float3(0.3, 0.59, 0.11));
    l = 1 - exp(-0.9 * l);
    return float4(lerp(float3(0.13, 0.08, 0.03), float3(0.95, 0.88, 0.68), l), 1);
}
// The screen: a bulging glass in a rounded frame, standing out of the back face (+Y; X across, Z up; the mesh is
// centred). Its own measure d runs from 0 in the middle through kGlass, the glass's edge, to 1, the frame's outer edge.
// Lengths across and up are in halves of the screen's side.
static const float kGlass = 0.88;
float shape(float2 uv) { // round (scrN.z 0) or square with slightly rounded corners (1)
    float2 a = abs(uv), q = a - 0.86;
    return scrN.z > 0.5 ? 0.86 + length(max(q, 0)) + min(max(q.x, q.y), 0) : length(uv);
}
// How far out of the back face the surface stands at d (x), and how that changes with d (y).
float2 relief(float d) {
    if (d < kGlass) return float2(0.17 - 0.11 * d * d / (kGlass * kGlass), -0.22 * d / (kGlass * kGlass));
    float t = saturate((d - kGlass) / (1 - kGlass)), s = sqrt(max(t * (1 - t), 0.01));
    return float2(0.06 * (1 - t) + 0.3 * sqrt(t * (1 - t)), (0.15 * (1 - 2 * t) / s - 0.06) / (1 - kGlass));
}
static const uint kSegs = 64, kGlassRows = 6, kFrameRows = 10; // kScreenVertices counts them
struct SO { float4 pos : SV_Position; float2 uv : TEXCOORD0; float3 toEye : TEXCOORD1; float d : TEXCOORD2; };
SO vs_screen(uint id : SV_VertexID) {
    SO o;
    uint quad = id / 6, corner = id % 6;
    uint row = quad / kSegs + (corner == 1 || corner == 2 || corner == 4 ? 1 : 0);
    uint seg = quad % kSegs + (corner == 2 || corner == 4 || corner == 5 ? 1 : 0);
    float d = row <= kGlassRows ? kGlass * row / kGlassRows
                                : 1 - (1 - kGlass) * (0.5 + 0.5 * cos(3.14159265 * (row - kGlassRows) / kFrameRows));
    float2 dir;
    sincos(6.2831853 * (seg % kSegs) / kSegs, dir.y, dir.x);
    float lo = 0, hi = 1.5; // along dir to where the shape's measure is d
    for (int n = 0; n < 12; ++n) {
        float mid = (lo + hi) * 0.5;
        if (shape(dir * mid) < d) lo = mid; else hi = mid;
    }
    float2 uv = dir * (row == 0 ? 0 : hi);
    float3 p = float3(scr.x - uv.x * scr.w, 14.3 + scr.z + relief(d).x * scr.w, scr.y + uv.y * scr.w);
    float4 q = float4(dot(m0, float4(p, 1)), dot(m1, float4(p, 1)), dot(m2, float4(p, 1)), 1);
    o.pos = float4(dot(q, c[10]), dot(q, c[11]), dot(q, c[12]), dot(q, c[13]));
    o.uv = uv;
    o.d = d;
    // The eye in the screen's own axes: right, up, out of it.
    float3 e = c[14].xyz - q.xyz;
    o.toEye = float3(-dot(e, float3(m0.x, m1.x, m2.x)), dot(e, float3(m0.z, m1.z, m2.z)), dot(e, float3(m0.y, m1.y, m2.y)));
    if (other_hands()) o.pos = float4(0, 0, -1, 1);
    return o;
}
// The eye image's alpha: 1 on the foreground (the mask), 0 elsewhere (eye_alpha).
float4 vs_full(uint id : SV_VertexID) : SV_Position {
    return float4((id & 1) ? 3 : -1, (id & 2) ? -3 : 1, 0, 1);
}
float4 ps_alpha(float4 p : SV_Position) : SV_Target {
    float2 t = p.xy * eye.xy; // eye.xy: 1 / the image's size, for this pass only
    return float4(0, 0, 0, is_hand(t) ? 1 : 0);
}
Texture2D pic : register(t3);
// The picture out of focus: a disc of `radius` (of the picture's width), each tap from the mip its share covers.
float3 soft(float2 t, float radius) {
    float lod = max(0, log2(radius * 768 / 3));
    float3 sum = pic.SampleLevel(clampSmp, t, lod).rgb;
    for (int n = 1; n < 24; ++n) {
        float s, co;
        sincos(n * 2.39996, s, co);
        sum += pic.SampleLevel(clampSmp, t + float2(co, s) * radius * sqrt(n / 24.0), lod).rgb;
    }
    return sum / 24;
}
// The mark in the middle, the size the game's own camera view gives it (its HUD's CameraOverlay, a 720-line stage): a
// thin grey circle round a dark see-through ring, clear in the middle.
float3 mark(float3 col, float2 at) {
    float r = length(at), w = max(fwidth(r), 1e-4);
    col *= 1 - 0.557 * smoothstep(0.039 - w, 0.039 + w, r) * (1 - smoothstep(0.155 - w, 0.155 + w, r));
    float ring = smoothstep(0.149 - w, 0.149 + w, r) * (1 - smoothstep(0.155 - w, 0.155 + w, r));
    return lerp(col, float3(0.37, 0.37, 0.37), 0.75 * ring);
}
float4 ps_screen(SO i) : SV_Target {
    float d = i.d;
    float3 v = normalize(i.toEye);
    // The picture lies behind the glass, so it moves against the frame as the eye does and each eye sees it deeper.
    float2 at = i.uv - v.xy / max(v.z, 0.25) * 0.25;
    float3 marked = mark(float3(1, 1, 1), at), dark = mark(float3(0, 0, 0), at);
    float3 col;
    if (d < kGlass) {
        // In focus in the middle and soft towards the frame, as the game's own camera view is; out of focus as a whole
        // the further the camera points out of what the eye sees.
        float2 t = at * float2(0.5, -0.5) + 0.5;
        float4 all = pic.SampleLevel(clampSmp, 0.5, 16);
        float away = saturate(max(pic.SampleLevel(clampSmp, t, 4).a, 1.6 * all.a));
        col = soft(t, 0.016 * smoothstep(0.35, 0.88, d) + 0.085 * away);
        col = dark + col * (marked - dark);
        col *= 1 - smoothstep(0.85, 1.05, shape(at)); // past the picture's edge, the dark inside of the camera
        // Convex glass: the light above slides over it as the camera turns, and its rim mirrors the room. Both are as
        // bright as the room is.
        float3 g = normalize(float3(i.uv * 0.55, 1));
        float3 m = reflect(-v, g);
        float sun = saturate(dot(m, normalize(float3(-0.45, 0.75, 0.6))));
        float rim = pow(1 - saturate(dot(g, v)), 3);
        col = col * (1 - 0.5 * rim) + (all.rgb + 0.02) * (0.9 * pow(sun, 40) + 0.12 * pow(sun, 5) + 0.6 * rim);
        col *= 1 - 0.55 * smoothstep(0.7, 0.88, d); // the frame's shade on the glass
    } else {
        // The brass frame, lit from the upper left, with a glint where it faces between the light and the eye.
        float3 n = normalize(float3(-relief(d).y * i.uv / max(length(i.uv), 1e-4), 1));
        float3 l = normalize(float3(-0.5, 0.7, 0.5));
        col = float3(0.42, 0.33, 0.2) * (0.25 + 0.85 * saturate(dot(n, l))) +
              float3(0.5, 0.42, 0.28) * pow(saturate(dot(n, normalize(l + v))), 24);
        col *= smoothstep(1.0, 0.985, d) * 0.85 + 0.15; // the seam with the body
    }
    return float4(lerp(col, float3(4, 4, 4), k.z), 1);
}
Texture2D tex : register(t0);
SamplerState smp : register(s0);
float4 ps_main(VO i) : SV_Target {
    float3 albedo = tex.Sample(smp, i.uv).rgb;
    float lit = abs(dot(normalize(i.n), normalize(i.toEye)));
    return float4(albedo * (k.y + k.x * lit), 1);
}
)";

bool compile(ID3D11Device* dev, const char* entry, const char* target, ID3DBlob** out) {
    ID3DBlob* err = nullptr;
    const HRESULT hr = D3DCompile(kHlsl, strlen(kHlsl), "camera_render", nullptr, nullptr, entry, target,
                                  D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, &err);
    if (FAILED(hr)) BVR_LOG("[camdraw] %s did not compile: %s", entry, err ? static_cast<const char*>(err->GetBufferPointer()) : "?");
    rel(err);
    return SUCCEEDED(hr);
}
bool full_vs(ID3D11Device* dev) {
    if (g_fullVs) return true;
    ID3DBlob* b = nullptr;
    const bool ok = compile(dev, "vs_full", "vs_4_0", &b) &&
                    SUCCEEDED(dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &g_fullVs));
    rel(b);
    return ok;
}

bool create(ID3D11Device* dev) {
    const camera_model::Model& m = g_model;
    D3D11_BUFFER_DESC bd{};
    D3D11_SUBRESOURCE_DATA sd{};
    bd.Usage = D3D11_USAGE_IMMUTABLE;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.ByteWidth = static_cast<UINT>(m.vertices.size() * sizeof(camera_model::Vertex));
    sd.pSysMem = m.vertices.data();
    if (FAILED(dev->CreateBuffer(&bd, &sd, &g_vb))) return false;
    bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    bd.ByteWidth = static_cast<UINT>(m.indices.size() * 2);
    sd.pSysMem = m.indices.data();
    if (FAILED(dev->CreateBuffer(&bd, &sd, &g_ib))) return false;
    bd = {};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.ByteWidth = 128;
    if (FAILED(dev->CreateBuffer(&bd, nullptr, &g_cb))) return false;

    D3D11_TEXTURE2D_DESC td{};
    td.Width = td.Height = m.texSize;
    td.MipLevels = m.mipCount;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_BC1_UNORM_SRGB;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA mips[16]{};
    size_t off = 0;
    for (uint32_t i = 0, s = m.texSize; i < m.mipCount && i < 16; ++i, s >>= 1) {
        mips[i].pSysMem = m.dxt1.data() + off;
        mips[i].SysMemPitch = (s / 4) * 8;
        off += static_cast<size_t>(s / 4) * (s / 4) * 8;
    }
    ID3D11Texture2D* tex = nullptr;
    if (FAILED(dev->CreateTexture2D(&td, mips, &tex))) return false;
    const HRESULT hr = dev->CreateShaderResourceView(tex, nullptr, &g_srv);
    rel(tex);
    if (FAILED(hr)) return false;
    D3D11_SAMPLER_DESC smp{};
    smp.Filter = D3D11_FILTER_ANISOTROPIC;
    smp.MaxAnisotropy = 8;
    smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    smp.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(dev->CreateSamplerState(&smp, &g_sampler))) return false;

    smp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (FAILED(dev->CreateSamplerState(&smp, &g_clamp))) return false;
    {
        ID3DBlob *svs = nullptr, *sps = nullptr;
        const bool sok = compile(dev, "vs_screen", "vs_4_0", &svs) && compile(dev, "ps_screen", "ps_4_0", &sps) &&
                         SUCCEEDED(dev->CreateVertexShader(svs->GetBufferPointer(), svs->GetBufferSize(), nullptr,
                                                           &g_screenVs)) &&
                         SUCCEEDED(dev->CreatePixelShader(sps->GetBufferPointer(), sps->GetBufferSize(), nullptr,
                                                          &g_screenPs));
        rel(svs);
        rel(sps);
        if (!sok) return false;
        ID3DBlob *pvs = nullptr, *pps = nullptr;
        const bool pok = compile(dev, "vs_pic", "vs_4_0", &pvs) && compile(dev, "ps_pic", "ps_4_0", &pps) &&
                         SUCCEEDED(dev->CreateVertexShader(pvs->GetBufferPointer(), pvs->GetBufferSize(), nullptr,
                                                           &g_picVs)) &&
                         SUCCEEDED(dev->CreatePixelShader(pps->GetBufferPointer(), pps->GetBufferSize(), nullptr,
                                                          &g_picPs));
        rel(pvs);
        rel(pps);
        if (!pok) return false;
        D3D11_TEXTURE2D_DESC pd{};
        pd.Width = pd.Height = kPicSize;
        pd.MipLevels = 0; // all of them, for the blur
        pd.ArraySize = 1;
        pd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; // the scene's own range: the game's tone map still applies
        pd.SampleDesc.Count = 1;
        pd.Usage = D3D11_USAGE_DEFAULT;
        pd.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        pd.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        if (FAILED(dev->CreateTexture2D(&pd, nullptr, &g_pic)) ||
            FAILED(dev->CreateRenderTargetView(g_pic, nullptr, &g_picRtv)) ||
            FAILED(dev->CreateShaderResourceView(g_pic, nullptr, &g_picSrv)))
            return false;
        pd.MipLevels = 1;
        pd.MiscFlags = 0;
        pd.Width = kPhotoW;
        pd.Height = kPhotoH;
        if (FAILED(dev->CreateTexture2D(&pd, nullptr, &g_photo)) ||
            FAILED(dev->CreateRenderTargetView(g_photo, nullptr, &g_photoRtv)) ||
            FAILED(dev->CreateShaderResourceView(g_photo, nullptr, &g_photoSrv)))
            return false;
    }
    ID3DBlob *vsb = nullptr, *psb = nullptr;
    bool ok = compile(dev, "vs_main", "vs_4_0", &vsb) && compile(dev, "ps_main", "ps_4_0", &psb);
    ok = ok && SUCCEEDED(dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &g_vs)) &&
         SUCCEEDED(dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &g_ps));
    const D3D11_INPUT_ELEMENT_DESC il[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    ok = ok && SUCCEEDED(dev->CreateInputLayout(il, 3, vsb->GetBufferPointer(), vsb->GetBufferSize(), &g_il));
    rel(vsb);
    rel(psb);
    ok = ok && full_vs(dev) && compile(dev, "ps_erase", "ps_4_0", &vsb) && compile(dev, "ps_put", "ps_4_0", &psb) &&
         SUCCEEDED(dev->CreatePixelShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &g_erasePs)) &&
         SUCCEEDED(dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &g_putPs));
    rel(vsb);
    rel(psb);
    if (!ok) return false;
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE; // the hands may be mirrored: no winding to trust
    rd.DepthClipEnable = TRUE;
    if (FAILED(dev->CreateRasterizerState(&rd, &g_rs))) return false;
    D3D11_BLEND_DESC bl{};
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(dev->CreateBlendState(&bl, &g_blend))) return false;
    for (int f = D3D11_COMPARISON_LESS; f <= D3D11_COMPARISON_ALWAYS; ++f) {
        D3D11_DEPTH_STENCIL_DESC dd{};
        dd.DepthEnable = TRUE;
        dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        dd.DepthFunc = static_cast<D3D11_COMPARISON_FUNC>(f);
        if (FAILED(dev->CreateDepthStencilState(&dd, &g_dss[f]))) return false;
    }
    BVR_LOG("[camdraw] ready: %zu vertices, %zu triangles, texture %u (%u mips)", m.vertices.size(),
            m.indices.size() / 3, m.texSize, m.mipCount);
    return true;
}

// The hands' bind space is their Havok skeleton's reference pose (NEWPlayerHands: the vertices weighted to Bip01_R_Hand
// sit about it, tools\bsmesh, 2026-12-16). Bip01_R_Hand there, and R_grip in Bip01_R_Hand's frame - the frame weapons
// hang on, centred in the palm. Rotations row-major, column vectors.
mirror::Aff hand_bind() {
    mirror::Aff a;
    const float R[9] = {0.03814f, 0.00177f, 0.99927f, -0.03517f, 0.99938f, -0.00043f, -0.99865f, -0.03513f, 0.03818f};
    memcpy(a.R, R, sizeof R);
    a.t[0] = -2.96351f;
    a.t[1] = 25.94583f;
    a.t[2] = -72.50496f;
    return a;
}
mirror::Aff grip_in_hand() {
    mirror::Aff a;
    const float R[9] = {0.99865f, -0.03517f, 0.03814f, 0.03513f, 0.99938f, 0.00177f, -0.03818f, -0.00043f, 0.99927f};
    memcpy(a.R, R, sizeof R);
    a.t[0] = 3.96901f;
    a.t[1] = -2.02186f;
    a.t[2] = -0.14792f;
    return a;
}

// Rotation about x, then y, then z (degrees), as an Aff.
mirror::Aff turn(const float deg[3]) {
    mirror::Aff r;
    for (int a = 0; a < 3; ++a) {
        const float t = deg[a] * 3.14159265f / 180.0f, c = cosf(t), s = sinf(t);
        mirror::Aff q;
        const int i = (a + 1) % 3, j = (a + 2) % 3;
        q.R[i * 3 + i] = c;
        q.R[i * 3 + j] = -s;
        q.R[j * 3 + i] = s;
        q.R[j * 3 + j] = c;
        r = mirror::mul(q, r);
    }
    return r;
}

// Saves and puts back everything the draw touches.
struct Saved {
    ID3D11DeviceContext* ctx;
    ID3D11BlendState* blend = nullptr;
    float blendFactor[4] = {};
    UINT sampleMask = 0;
    ID3D11DepthStencilState* ds = nullptr;
    UINT stencilRef = 0;
    ID3D11RasterizerState* rs = nullptr;
    D3D11_PRIMITIVE_TOPOLOGY topo = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11InputLayout* il = nullptr;
    ID3D11Buffer* vb = nullptr;
    UINT vbStride = 0, vbOffset = 0;
    ID3D11Buffer* ib = nullptr;
    DXGI_FORMAT ibFormat = DXGI_FORMAT_UNKNOWN;
    UINT ibOffset = 0;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    ID3D11GeometryShader* gs = nullptr;
    ID3D11Buffer* vcb = nullptr;
    ID3D11Buffer* pcb = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    ID3D11SamplerState* smp = nullptr;
    ID3D11ShaderResourceView* srv1 = nullptr;
    ID3D11SamplerState* smp1 = nullptr;
    ID3D11ShaderResourceView* srv2 = nullptr;
    ID3D11ShaderResourceView* srv3 = nullptr;
    explicit Saved(ID3D11DeviceContext* c) : ctx(c) {
        ctx->OMGetBlendState(&blend, blendFactor, &sampleMask);
        ctx->OMGetDepthStencilState(&ds, &stencilRef);
        ctx->RSGetState(&rs);
        ctx->IAGetPrimitiveTopology(&topo);
        ctx->IAGetInputLayout(&il);
        ctx->IAGetVertexBuffers(0, 1, &vb, &vbStride, &vbOffset);
        ctx->IAGetIndexBuffer(&ib, &ibFormat, &ibOffset);
        ctx->VSGetShader(&vs, nullptr, nullptr);
        ctx->PSGetShader(&ps, nullptr, nullptr);
        ctx->GSGetShader(&gs, nullptr, nullptr);
        ctx->VSGetConstantBuffers(1, 1, &vcb);
        ctx->PSGetConstantBuffers(1, 1, &pcb);
        ctx->PSGetShaderResources(0, 1, &srv);
        ctx->PSGetSamplers(0, 1, &smp);
        ctx->PSGetShaderResources(1, 1, &srv1);
        ctx->PSGetSamplers(1, 1, &smp1);
        ctx->PSGetShaderResources(2, 1, &srv2);
        ctx->PSGetShaderResources(3, 1, &srv3);
    }
    ~Saved() {
        ctx->OMSetBlendState(blend, blendFactor, sampleMask);
        ctx->OMSetDepthStencilState(ds, stencilRef);
        ctx->RSSetState(rs);
        ctx->IASetPrimitiveTopology(topo);
        ctx->IASetInputLayout(il);
        ctx->IASetVertexBuffers(0, 1, &vb, &vbStride, &vbOffset);
        ctx->IASetIndexBuffer(ib, ibFormat, ibOffset);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->GSSetShader(gs, nullptr, 0);
        ctx->VSSetConstantBuffers(1, 1, &vcb);
        ctx->PSSetConstantBuffers(1, 1, &pcb);
        ctx->PSSetShaderResources(0, 1, &srv);
        ctx->PSSetSamplers(0, 1, &smp);
        ctx->PSSetShaderResources(1, 1, &srv1);
        ctx->PSSetSamplers(1, 1, &smp1);
        ctx->PSSetShaderResources(2, 1, &srv2);
        ctx->PSSetShaderResources(3, 1, &srv3);
        rel(srv1); rel(smp1); rel(srv2); rel(srv3);
        rel(blend); rel(ds); rel(rs); rel(il); rel(vb); rel(ib); rel(vs); rel(ps); rel(gs); rel(vcb); rel(pcb);
        rel(srv); rel(smp);
    }
};

// The hands' base pass: an HDR target and a depth test that is not EQUAL (their light passes re-draw them EQUAL,
// additively; drawing the camera there would add it again). The function to use, or 0 to skip this draw.
D3D11_COMPARISON_FUNC base_pass_func(ID3D11DeviceContext* ctx) {
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    ctx->OMGetRenderTargets(1, &rtv, &dsv);
    D3D11_COMPARISON_FUNC f = static_cast<D3D11_COMPARISON_FUNC>(0);
    if (rtv && dsv) {
        D3D11_RENDER_TARGET_VIEW_DESC rd{};
        rtv->GetDesc(&rd);
        ID3D11DepthStencilState* ds = nullptr;
        UINT ref = 0;
        ctx->OMGetDepthStencilState(&ds, &ref);
        D3D11_DEPTH_STENCIL_DESC dd{};
        if (ds) ds->GetDesc(&dd);
        if (rd.Format == DXGI_FORMAT_R11G11B10_FLOAT && ds && dd.DepthEnable && dd.DepthFunc != D3D11_COMPARISON_EQUAL &&
            dd.DepthFunc != D3D11_COMPARISON_NEVER)
            f = dd.DepthFunc;
        static D3D11_COMPARISON_FUNC s_logged = static_cast<D3D11_COMPARISON_FUNC>(-1);
        if (dd.DepthFunc != s_logged) {
            s_logged = dd.DepthFunc;
            BVR_LOG("[camdraw] a hands draw: target format %d, depth %s func %d write %d", rd.Format,
                    dd.DepthEnable ? "on" : "off", dd.DepthFunc, dd.DepthWriteMask);
        }
        rel(ds);
    }
    rel(rtv);
    rel(dsv);
    return f;
}

// The camera's body in the right wrist's frame: R_grip in it, the placement, the scale.
mirror::Aff in_wrist(const Camera& cam) {
    mirror::Aff place = turn(cam.turnDeg);
    memcpy(place.t, cam.offsetUu, sizeof place.t);
    for (float& v : place.R) v *= cam.scale;
    return mirror::mul(grip_in_hand(), place);
}

// Our constants for this draw: mesh -> hands mesh space (the drawn hand, R_grip in it, the placement, the scale).
bool fill_cb(ID3D11DeviceContext* ctx, const Camera& cam, bool photo = false, float wide = 1.0f) {
    mirror::Aff skin, mx;
    if (!palette::hand_skin(cam.left, &skin, &mx)) return false;
    const mirror::Aff m = mirror::mul(mirror::mul(skin, mirror::mul(mx, hand_bind())), in_wrist(cam));
    // The mesh's X runs to the viewer's left, so a picture laid out along it is mirrored. The camera's screen lies along
    // it too and shows it right; the photo is seen on its own and is turned round here. In the left hand the rig's
    // mirror (mx) has turned it already.
    const float det = m.R[0] * (m.R[4] * m.R[8] - m.R[5] * m.R[7]) - m.R[1] * (m.R[3] * m.R[8] - m.R[5] * m.R[6]) +
                      m.R[2] * (m.R[3] * m.R[7] - m.R[4] * m.R[6]);
    if (photo && det > 0) wide = -wide;
    float cb[32] = {m.R[0], m.R[1], m.R[2], m.t[0], m.R[3], m.R[4], m.R[5], m.t[1],
                    m.R[6], m.R[7], m.R[8], m.t[2], 1.0f, 0.35f, cam.flash, cam.tanHalfCone,
                    cam.eye[0], cam.eye[1], cam.eye[2], cam.eyeValid ? kEyeReachUu * kEyeReachUu : 0.0f,
                    cam.screenAt[0], cam.screenAt[1], cam.screenAt[2], cam.screenHalf,
                    wide, 0.0f, cam.screenSquare ? 1.0f : 0.0f, 0.0f,
                    cam.eye2[0], cam.eye2[1], cam.eye2[2], cam.eye2Valid ? 1.0f : 0.0f};
    D3D11_MAPPED_SUBRESOURCE ms{};
    if (FAILED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return false;
    memcpy(ms.pData, cb, sizeof cb);
    ctx->Unmap(g_cb, 0);
    return true;
}

Camera current() {
    std::lock_guard<std::mutex> lock(g_camMutex);
    return g_cam;
}

// The picture (or the photo), from this eye's copies, with the game's hands constants still bound at VS b0.
bool draw_picture(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* target, UINT w, UINT h) {
    const Camera cam = current();
    if (!fill_cb(ctx, cam, target == g_photoRtv, static_cast<float>(w) / static_cast<float>(h))) return false;
    bvr::frame_inspector::ScopedSuppress quiet;
    Saved saved(ctx);
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    ctx->OMGetRenderTargets(1, &rtv, &dsv);
    D3D11_VIEWPORT vps[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT nvp = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    ctx->RSGetViewports(&nvp, vps);
    const D3D11_VIEWPORT vp{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
    ctx->OMSetRenderTargets(1, &target, nullptr);
    ctx->RSSetViewports(1, &vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(g_picVs, nullptr, 0);
    ctx->PSSetShader(g_picPs, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->VSSetConstantBuffers(1, 1, &g_cb);
    ctx->PSSetConstantBuffers(1, 1, &g_cb);
    ctx->PSSetShaderResources(1, 1, &g_sceneSrv);
    ctx->PSSetSamplers(1, 1, &g_clamp);
    ctx->RSSetState(g_rs);
    ctx->OMSetBlendState(g_blend, nullptr, 0xFFFFFFFF);
    ctx->OMSetDepthStencilState(g_dss[D3D11_COMPARISON_ALWAYS], 0);
    ctx->Draw(4, 0);
    ID3D11ShaderResourceView* none = nullptr;
    ctx->PSSetShaderResources(1, 1, &none);
    ctx->OMSetRenderTargets(1, &rtv, dsv);
    ctx->RSSetViewports(nvp, vps);
    rel(rtv);
    rel(dsv);
    return true;
}

void draw(ID3D11DeviceContext* ctx) {
    Camera cam;
    {
        std::lock_guard<std::mutex> lock(g_camMutex);
        cam = g_cam;
    }
    if (!cam.on || g_modelState.load(std::memory_order_acquire) != 1) return;
    if (!g_tried) {
        g_tried = true;
        ID3D11Device* dev = nullptr;
        ctx->GetDevice(&dev);
        g_ready = dev && create(dev);
        rel(dev);
        if (!g_ready) {
            BVR_LOG("[camdraw] could not make the camera's D3D objects - no camera drawn");
            g_modelState.store(-1, std::memory_order_release);
        }
    }
    if (!g_ready) return;
    const D3D11_COMPARISON_FUNC func = base_pass_func(ctx);
    if (!func) return;
    if (g_picPass && g_photoWanted.load(std::memory_order_relaxed) && draw_picture(ctx, g_photoRtv, kPhotoW, kPhotoH))
        g_photoDrawn = true;
    if (g_picPass && cam.screenOn && draw_picture(ctx, g_picRtv, kPicSize, kPicSize)) {
        ctx->GenerateMips(g_picSrv);
        g_picValid = true;
    }
    if (g_hideForeground) return;
    if (!fill_cb(ctx, cam)) return;

    bvr::frame_inspector::ScopedSuppress quiet;
    Saved saved(ctx);
    const UINT stride = sizeof(camera_model::Vertex), offset = 0;
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->IASetInputLayout(g_il);
    ctx->IASetVertexBuffers(0, 1, &g_vb, &stride, &offset);
    ctx->IASetIndexBuffer(g_ib, DXGI_FORMAT_R16_UINT, 0);
    ctx->VSSetShader(g_vs, nullptr, 0);
    ctx->PSSetShader(g_ps, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->VSSetConstantBuffers(1, 1, &g_cb);
    ctx->PSSetConstantBuffers(1, 1, &g_cb);
    ctx->PSSetShaderResources(0, 1, &g_srv);
    ctx->PSSetSamplers(0, 1, &g_sampler);
    ctx->RSSetState(g_rs);
    ctx->OMSetBlendState(g_blend, nullptr, 0xFFFFFFFF);
    ctx->OMSetDepthStencilState(g_dss[func], 0);
    ctx->DrawIndexed(static_cast<UINT>(g_model.indices.size()), 0, 0);
    temporal::mask_mod_draw(ctx, static_cast<unsigned>(g_model.indices.size()), true);
    if (cam.screenOn && g_picValid) {
        ctx->IASetInputLayout(nullptr);
        ctx->VSSetShader(g_screenVs, nullptr, 0);
        ctx->PSSetShader(g_screenPs, nullptr, 0);
        ctx->PSSetShaderResources(3, 1, &g_picSrv);
        ctx->PSSetSamplers(1, 1, &g_clamp);
        ctx->Draw(kScreenVertices, 0);
        temporal::mask_mod_draw(ctx, kScreenVertices, false);
    }
    if (g_draws.fetch_add(1, std::memory_order_relaxed) == 0) BVR_LOG("[camdraw] the camera drawn with the hands");
}

} // namespace

void register_eye_alpha();
void init(const bvr::pattern_scan::ProcessImage&) {
    register_eye_alpha();
    bvr::frame_inspector::set_mesh_skip([](unsigned) { return g_dropDraw; });
    CreateThread(
        nullptr, 0,
        [](void*) -> DWORD {
            const bool ok = camera_model::load(g_model);
            if (ok) { // centred on its bounds, so the placement turns it about its middle
                float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
                for (const auto& v : g_model.vertices)
                    for (int a = 0; a < 3; ++a) {
                        lo[a] = (std::min)(lo[a], v.pos[a]);
                        hi[a] = (std::max)(hi[a], v.pos[a]);
                    }
                // The game's camera has its shutter button at the far end from the hand that holds it here: turned
                // round along its X, the button is under that hand's fingers, in either hand.
                for (auto& v : g_model.vertices) {
                    for (int a = 0; a < 3; ++a) v.pos[a] -= 0.5f * (lo[a] + hi[a]);
                    v.pos[0] = -v.pos[0];
                    v.normal[0] = -v.normal[0];
                }
                BVR_LOG("[camdraw] the mesh's bounds: %.1f x %.1f x %.1f uu", hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]);
            }
            g_modelState.store(ok ? 1 : -1, std::memory_order_release);
            return 0;
        },
        nullptr, 0, nullptr);
}

void set_camera(const Camera& c) {
    std::lock_guard<std::mutex> lock(g_camMutex);
    g_cam = c;
}

bool body_in_wrist(mirror::Aff* out) {
    std::lock_guard<std::mutex> lock(g_camMutex);
    if (!g_cam.on) return false;
    *out = in_wrist(g_cam);
    return true;
}

bool failed() { return g_modelState.load(std::memory_order_acquire) < 0; }

void take_photo(bool wanted) {
    g_photoValid.store(false, std::memory_order_relaxed);
    g_photoWanted.store(wanted, std::memory_order_relaxed);
}

bool dropped_draw() { return g_dropDraw; }

// The depth right after the hands' base pass: the hands' mask. D24S8 is copied as R24G8 and read as R24 unorm;
// another format, and the screen shows the hands.
void copy_depth(ID3D11DeviceContext* ctx, ID3D11DepthStencilView* dsv) {
    if (!dsv) return;
    ID3D11Resource* res = nullptr;
    dsv->GetResource(&res);
    ID3D11Texture2D* src = nullptr;
    if (res) res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&src));
    rel(res);
    if (!src) return;
    D3D11_TEXTURE2D_DESC d{};
    src->GetDesc(&d);
    if (!g_depth || d.Width != g_depthDesc.Width || d.Height != g_depthDesc.Height || d.Format != g_depthDesc.Format) {
        rel(g_depthSrv);
        rel(g_depth);
        g_depthDesc = d;
        DXGI_FORMAT tex = DXGI_FORMAT_UNKNOWN, view = DXGI_FORMAT_UNKNOWN;
        if (d.Format == DXGI_FORMAT_D24_UNORM_S8_UINT || d.Format == DXGI_FORMAT_R24G8_TYPELESS) {
            tex = DXGI_FORMAT_R24G8_TYPELESS; view = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        } else if (d.Format == DXGI_FORMAT_D32_FLOAT || d.Format == DXGI_FORMAT_R32_TYPELESS) {
            tex = DXGI_FORMAT_R32_TYPELESS; view = DXGI_FORMAT_R32_FLOAT;
        }
        if (tex && d.SampleDesc.Count == 1 && d.MipLevels == 1 && d.ArraySize == 1) {
            D3D11_TEXTURE2D_DESC c = d;
            c.Format = tex;
            c.Usage = D3D11_USAGE_DEFAULT;
            c.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            c.CPUAccessFlags = 0;
            c.MiscFlags = 0;
            D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
            sd.Format = view;
            sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            sd.Texture2D.MipLevels = 1;
            ID3D11Device* dev = nullptr;
            ctx->GetDevice(&dev);
            if (dev && SUCCEEDED(dev->CreateTexture2D(&c, nullptr, &g_depth)))
                dev->CreateShaderResourceView(g_depth, &sd, &g_depthSrv);
            rel(dev);
        }
        BVR_LOG("[camdraw] the screen's depth copy: %ux%u format %d%s", d.Width, d.Height, d.Format,
                g_depthSrv ? "" : " - not readable, the screen shows the hands");
    }
    if (g_depthSrv) {
        bvr::frame_inspector::ScopedSuppress quiet;
        ctx->CopyResource(g_depth, src);
    }
    rel(src);
}

// The target behind `rtv`, copied into a texture of its own the shaders can read.
bool copy_colour(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11Texture2D** to, ID3D11ShaderResourceView** srv,
                 D3D11_TEXTURE2D_DESC* had) {
    ID3D11Resource* res = nullptr;
    if (rtv) rtv->GetResource(&res);
    ID3D11Texture2D* src = nullptr;
    if (res) res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&src));
    rel(res);
    if (!src) return false;
    D3D11_TEXTURE2D_DESC d{};
    src->GetDesc(&d);
    if (!*to || d.Width != had->Width || d.Height != had->Height || d.Format != had->Format) {
        rel(*srv);
        rel(*to);
        D3D11_TEXTURE2D_DESC c = d;
        c.MipLevels = 1;
        c.ArraySize = 1;
        c.SampleDesc.Count = 1;
        c.SampleDesc.Quality = 0;
        c.Usage = D3D11_USAGE_DEFAULT;
        c.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        c.CPUAccessFlags = 0;
        c.MiscFlags = 0;
        ID3D11Device* dev = nullptr;
        ctx->GetDevice(&dev);
        if (dev && SUCCEEDED(dev->CreateTexture2D(&c, nullptr, to))) dev->CreateShaderResourceView(*to, nullptr, srv);
        rel(dev);
        *had = d;
        BVR_LOG("[camdraw] a copy of the scene: %ux%u format %d, %u sample(s)%s", d.Width, d.Height, d.Format,
                d.SampleDesc.Count, *srv ? "" : " - COULD NOT MAKE IT");
    }
    if (*srv) {
        bvr::frame_inspector::ScopedSuppress quiet;
        if (d.SampleDesc.Count > 1) ctx->ResolveSubresource(*to, 0, src, 0, d.Format);
        else if (d.MipLevels == 1 && d.ArraySize == 1) ctx->CopyResource(*to, src);
        else ctx->CopySubresourceRegion(*to, 0, 0, 0, 0, src, 0, nullptr);
    }
    rel(src);
    return *srv != nullptr;
}

// A full-screen pass over the foreground's pixels of the base pass' target and depth.
void base_pixels(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps, D3D11_COMPARISON_FUNC func) {
    bvr::frame_inspector::ScopedSuppress quiet;
    Saved saved(ctx);
    ID3D11RenderTargetView* rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView* dsv = nullptr;
    ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, &dsv);
    D3D11_VIEWPORT vps[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT nvp = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    ctx->RSGetViewports(&nvp, vps);
    const D3D11_VIEWPORT vp{0, 0, static_cast<float>(g_baseDesc.Width), static_cast<float>(g_baseDesc.Height), 0, 1};
    ctx->OMSetRenderTargets(1, &g_baseRtv, g_baseDsv);
    ctx->RSSetViewports(1, &vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(g_fullVs, nullptr, 0);
    ctx->PSSetShader(ps, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->PSSetShaderResources(1, 1, &g_baseSrv);
    ctx->PSSetShaderResources(2, 1, &g_depthSrv);
    ctx->RSSetState(g_rs);
    ctx->OMSetBlendState(g_blend, nullptr, 0xFFFFFFFF);
    ctx->OMSetDepthStencilState(g_dss[func], 0);
    ctx->Draw(3, 0);
    ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, dsv);
    ctx->RSSetViewports(nvp, vps);
    for (auto*& r : rtv) rel(r);
    rel(dsv);
}

void set_aside(ID3D11DeviceContext* ctx) {
    if (!g_baseRtv || !g_baseDsv || !copy_colour(ctx, g_baseRtv, &g_base, &g_baseSrv, &g_baseDesc)) return;
    if (g_baseDesc.SampleDesc.Count > 1) return;
    base_pixels(ctx, g_erasePs, D3D11_COMPARISON_ALWAYS);
    g_aside = true;
}

// By depth: a hand that reaches into a wall stays behind it.
void put_back(ID3D11DeviceContext* ctx) {
    g_aside = false;
    g_sceneClean = copy_colour(ctx, g_baseRtv, &g_scene, &g_sceneSrv, &g_sceneDesc);
    base_pixels(ctx, g_putPs, D3D11_COMPARISON_LESS_EQUAL);
}

// The hands' first light pass of each eye (after the eye's depth + stencil clear and its base pass; without that
// clear seen, the first hands draw after a gap): this eye's scene, copied for the screen's picture.
void before_draw(ID3D11DeviceContext* ctx, unsigned indexCount) {
    g_dropDraw = false;
    if (!ctx) return;
    if (g_hideForeground || g_maskPending || g_aside) {
        D3D11_VIEWPORT vp{};
        UINT nv = 1;
        ctx->RSGetViewports(&nv, &vp);
        const bool foreground = nv && vp.MaxDepth <= 0.5f; // viewport depth 0..0.01, base and light passes alike
        g_dropDraw = g_hideForeground && foreground;
        if (g_aside && foreground) put_back(ctx);
        if (g_maskPending && foreground && g_wantAside && !g_baseRtv) ctx->OMGetRenderTargets(1, &g_baseRtv, &g_baseDsv);
        if (g_maskPending && nv && !foreground) { // past the foreground's base pass
            g_maskPending = false;
            ID3D11DepthStencilView* dsv = nullptr;
            ctx->OMGetRenderTargets(0, nullptr, &dsv);
            ID3D11Resource* res = nullptr;
            if (dsv) dsv->GetResource(&res);
            if (res && res == g_eyeDepthRes) {
                copy_depth(ctx, dsv);
                g_maskFresh = g_depthSrv != nullptr;
                if (g_wantAside && g_maskFresh) set_aside(ctx);
            }
            rel(res);
            rel(dsv);
        }
    }
    if (indexCount != patterns::kHandsIndexCount) return;
    const bool newPass = g_sawEyeClear ? g_eyeArmed && g_drawSeq - g_eyeClearSeq > 3 : g_drawSeq - g_handsSeq > 3;
    g_handsSeq = g_drawSeq;
    if (!newPass) return;
    g_eyeArmed = false;
    g_litNow = true;
    g_picPass = false;
    if (!picture_wanted() || !g_ready || !picture_eye()) return;
    if (!g_sceneClean) { // nothing was set aside: the hands are in this one
        ID3D11RenderTargetView* rtv = nullptr;
        ctx->OMGetRenderTargets(1, &rtv, nullptr);
        copy_colour(ctx, rtv, &g_scene, &g_sceneSrv, &g_sceneDesc);
        rel(rtv);
    }
    if (g_sceneSrv) {
        g_picPass = true;
        g_picPresent = bvr::d3d11_hook::present_count();
    }
}

void on_clear(ID3D11DepthStencilView* dsv, unsigned flags) {
    if ((flags & 3) != 3 || !dsv) return; // the eye's main depth + stencil; the shadow maps clear depth only
    if (static_cast<int32_t>(g_handsSeq - g_eyeClearSeq) >= 0) g_lit = g_litNow; // not after a clear no hands followed
    g_litNow = false;
    g_sawEyeClear = g_eyeArmed = true;
    g_eyeClearSeq = g_drawSeq;
    ID3D11Resource* res = nullptr;
    dsv->GetResource(&res);
    g_eyeDepthRes = res;
    rel(res);
    if (g_photoDrawn) {
        g_photoWanted.store(false, std::memory_order_relaxed);
        g_photoValid.store(true, std::memory_order_relaxed);
        BVR_LOG("[camdraw] the photo is taken");
    }
    g_photoDrawn = false;
    g_picPass = false; // the last eye's copy is not this one's
    g_hideForeground = hud_elements::photo_card_up();
    g_wantAside = g_ready && g_lit && !g_hideForeground && picture_wanted() && picture_eye();
    g_aside = g_sceneClean = false;
    rel(g_baseRtv);
    rel(g_baseDsv);
    g_maskPending = g_wantAside || screen_under_hands();
}

void after_draw(ID3D11DeviceContext* ctx, unsigned indexCount) {
    ++g_drawSeq;
    if (indexCount == patterns::kHandsIndexCount && ctx) draw(ctx);
}

namespace {
ID3D11PixelShader* g_alphaPs = nullptr;
ID3D11BlendState* g_alphaOnly = nullptr;
ID3D11Buffer* g_alphaCb = nullptr;
ID3D11SamplerState* g_alphaSmp = nullptr;
bool g_alphaTried = false, g_alphaReady = false;
struct ImageRtv { ID3D11Texture2D* tex; ID3D11RenderTargetView* rtv; };
ImageRtv g_imageRtvs[8] = {}; // the eye swapchains' images (a few each), views made once

bool alpha_create(ID3D11Device* dev) {
    ID3DBlob* ps = nullptr;
    bool ok = full_vs(dev) && compile(dev, "ps_alpha", "ps_4_0", &ps) &&
              SUCCEEDED(dev->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &g_alphaPs));
    rel(ps);
    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALPHA;
    D3D11_BUFFER_DESC cd{};
    cd.Usage = D3D11_USAGE_DYNAMIC;
    cd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    cd.ByteWidth = 128;
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    return ok && SUCCEEDED(dev->CreateBlendState(&bd, &g_alphaOnly)) && SUCCEEDED(dev->CreateBuffer(&cd, nullptr, &g_alphaCb)) &&
           SUCCEEDED(dev->CreateSamplerState(&sd, &g_alphaSmp));
}

ID3D11RenderTargetView* image_rtv(ID3D11Device* dev, ID3D11Texture2D* tex, int format) {
    for (auto& e : g_imageRtvs)
        if (e.tex == tex) return e.rtv;
    for (auto& e : g_imageRtvs)
        if (!e.tex) {
            D3D11_RENDER_TARGET_VIEW_DESC rd{};
            rd.Format = static_cast<DXGI_FORMAT>(format);
            rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            if (FAILED(dev->CreateRenderTargetView(tex, &rd, &e.rtv))) return nullptr;
            e.tex = tex;
            return e.rtv;
        }
    return nullptr; // ponytail: 8 images (two swapchains of 3); a runtime with more gets no mask past them
}

// The eye image's alpha from the foreground mask of the eye just rendered (core calls this right after the image
// is captured, the eye's own pass having just ended). Only while a screen is in the world.
bool eye_alpha(ID3D11DeviceContext* ctx, ID3D11Texture2D* image, int format, uint32_t w, uint32_t h) {
    if (!ctx || !image || !w || !h || !screen_under_hands() || !g_maskFresh || !g_depthSrv) return false;
    g_maskFresh = false;
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    if (!g_alphaTried) {
        g_alphaTried = true;
        g_alphaReady = dev && alpha_create(dev);
        BVR_LOG("[camdraw] the foreground's alpha for world screens %s", g_alphaReady ? "ready" : "could NOT be made");
    }
    ID3D11RenderTargetView* rtv = g_alphaReady && dev ? image_rtv(dev, image, format) : nullptr;
    rel(dev);
    if (!rtv) return false;
    const float cb[28] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                          1.0f / static_cast<float>(w), 1.0f / static_cast<float>(h), 0, 0};
    D3D11_MAPPED_SUBRESOURCE ms{};
    if (FAILED(ctx->Map(g_alphaCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return false;
    memcpy(ms.pData, cb, sizeof cb);
    ctx->Unmap(g_alphaCb, 0);

    bvr::frame_inspector::ScopedSuppress quiet;
    Saved saved(ctx);
    ID3D11RenderTargetView* oldRtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView* oldDsv = nullptr;
    ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldRtv, &oldDsv);
    D3D11_VIEWPORT vps[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT nvp = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    ctx->RSGetViewports(&nvp, vps);
    const D3D11_VIEWPORT vp{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    ctx->RSSetViewports(1, &vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(g_fullVs, nullptr, 0);
    ctx->PSSetShader(g_alphaPs, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->VSSetConstantBuffers(1, 1, &g_alphaCb);
    ctx->PSSetConstantBuffers(1, 1, &g_alphaCb);
    ctx->PSSetShaderResources(2, 1, &g_depthSrv);
    ctx->PSSetSamplers(1, 1, &g_alphaSmp);
    ctx->RSSetState(nullptr);
    ctx->OMSetBlendState(g_alphaOnly, nullptr, 0xFFFFFFFF);
    ctx->OMSetDepthStencilState(nullptr, 0);
    ctx->Draw(3, 0);
    ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldRtv, oldDsv);
    ctx->RSSetViewports(nvp, vps);
    for (auto* r : oldRtv) rel(r);
    rel(oldDsv);
    return true;
}
} // namespace

// The photo under the grading card (camera_render.h). Drawn below what the capture already holds, so the card's paper,
// its marks and its opening animation stay over it, and a capture that is not redrawn is not changed by a second call.
void draw_card_photo(ID3D11DeviceContext* ctx, ID3D11Texture2D* hud, uint32_t w, uint32_t h) {
    if (!ctx || !hud || !g_photoValid.load(std::memory_order_relaxed)) return;
    static ID3D11VertexShader* s_vs = nullptr;
    static ID3D11PixelShader* s_ps = nullptr;
    static ID3D11BlendState* s_under = nullptr;
    static bool s_tried = false, s_ready = false;
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    if (!s_tried && dev) {
        s_tried = true;
        ID3DBlob *vs = nullptr, *ps = nullptr;
        D3D11_BLEND_DESC bd{};
        auto& t = bd.RenderTarget[0];
        t.BlendEnable = TRUE;
        t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_INV_DEST_ALPHA;
        t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_ONE;
        t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        s_ready = compile(dev, "vs_card", "vs_4_0", &vs) && compile(dev, "ps_card", "ps_4_0", &ps) &&
                  SUCCEEDED(dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &s_vs)) &&
                  SUCCEEDED(dev->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &s_ps)) &&
                  SUCCEEDED(dev->CreateBlendState(&bd, &s_under));
        rel(vs);
        rel(ps);
        BVR_LOG("[camdraw] the photo on the grading card %s", s_ready ? "ready" : "could NOT be made");
    }
    ID3D11RenderTargetView* rtv = nullptr;
    if (s_ready && dev) dev->CreateRenderTargetView(hud, nullptr, &rtv);
    rel(dev);
    if (!rtv) return;

    bvr::frame_inspector::ScopedSuppress quiet;
    Saved saved(ctx);
    ID3D11RenderTargetView* oldRtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView* oldDsv = nullptr;
    ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldRtv, &oldDsv);
    D3D11_VIEWPORT vps[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT nvp = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    ctx->RSGetViewports(&nvp, vps);
    // The card's window in the HUD movie, out to the middle of its torn paper edge, which is opaque.
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    const D3D11_VIEWPORT vp{0.085f * fw, 0.115f * fh, 0.83f * fw, 0.78f * fh, 0, 1};
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    ctx->RSSetViewports(1, &vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(s_vs, nullptr, 0);
    ctx->PSSetShader(s_ps, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->PSSetShaderResources(3, 1, &g_photoSrv);
    ctx->PSSetSamplers(1, 1, &g_clamp);
    ctx->RSSetState(g_rs);
    ctx->OMSetBlendState(s_under, nullptr, 0xFFFFFFFF);
    ctx->OMSetDepthStencilState(g_dss[D3D11_COMPARISON_ALWAYS], 0);
    ctx->Draw(4, 0);
    ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldRtv, oldDsv);
    ctx->RSSetViewports(nvp, vps);
    for (auto* r : oldRtv) rel(r);
    rel(oldDsv);
    rel(rtv);
}

void register_eye_alpha() { bvr::vr::set_eye_alpha_writer(&eye_alpha); }

} // namespace bvr::b1r::camera_render
