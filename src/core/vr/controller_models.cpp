#ifdef BVR_WITH_OPENXR

#include <d3d11.h>
#include <d3dcompiler.h>
#include <windows.h>

#define XR_USE_GRAPHICS_API_D3D11
#include "core/vr/controller_models.h"

#include "core/gfx/glb.h"
#include "core/gfx/room_codec.h"
#include "core/vr/builtin_controller.h"
#include "core/vr/openxr_runtime.h"
#include "core/util/log.h"

#include <openxr/openxr_platform.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>

namespace bvr::vr::controller_models {
namespace {

constexpr uint32_t kMaxShown = 2;  // controllers
constexpr uint32_t kTile = 1024;   // the side of one eye's picture of one controller: about two texels per headset pixel at arm's length
constexpr UINT kSamples = 4;
constexpr float kNear = 0.02f, kFar = 10.0f;
constexpr uint64_t kRetryMs = 1000; // a controller that is asleep has no model yet

const char kShader[] = R"(
cbuffer Draw : register(b0) {
    column_major float4x4 world;
    column_major float4x4 viewProj;
    float4 color;
    float3 eye;  float textured;
    float gamma; float opacity; float2 pad;
};
Texture2D tex : register(t0);
SamplerState samp : register(s0);
struct V { float4 clip : SV_Position; float3 at : TEXCOORD0; float3 normal : TEXCOORD1; float2 uv : TEXCOORD2; };
V vs(float3 pos : POSITION, float3 normal : NORMAL, float2 uv : TEXCOORD0) {
    V o;
    float4 w = mul(world, float4(pos, 1));
    o.clip = mul(viewProj, w);
    o.at = w.xyz;
    o.normal = mul((float3x3)world, normal);
    o.uv = uv;
    return o;
}
// A lamp a little above the viewer's eyes: the menu's own light says nothing about the player's room.
float4 ps(V i) : SV_Target {
    float3 base = color.rgb * (textured > 0 ? tex.Sample(samp, i.uv).rgb : 1);
    float3 flat_ = cross(ddx(i.at), ddy(i.at));
    float3 n = dot(i.normal, i.normal) > 1e-8 ? i.normal : flat_;
    n /= max(length(n), 1e-8);
    float3 l = normalize(eye + float3(0, 0.4, 0) - i.at);
    float3 lit = base * (0.25 + 0.75 * abs(dot(n, l)));
    if (opacity < 1) { // over the game: a dark controller shows by its shape
        float edge = 1 - abs(dot(n, normalize(eye - i.at)));
        lit += float3(0.3, 0.75, 1) * (0.12 + 0.9 * edge * edge);
    }
    return float4(gamma > 0 ? pow(saturate(lit), 1 / 2.2) : lit, 1) * opacity; // premultiplied
}
// The standing model: a warm lamp in front of it, up and to the left, and the night from above.
Texture2D bumps : register(t1);
float4 stand(V i) : SV_Target {
    float3 ax = normalize(world._m00_m10_m20), ay = normalize(world._m01_m11_m21), az = normalize(world._m02_m12_m22);
    float3 n = normalize(i.normal);
    float3 t = normalize(ax - n * dot(ax, n) + az * 1e-4);
    float3 bump = bumps.Sample(samp, i.uv).xyz * 2 - 1;
    n = normalize(t * bump.x - cross(n, t) * bump.y + n * bump.z);
    float3 base = tex.Sample(samp, i.uv).rgb;
    float3 l = world._m03_m13_m23 - ax * 0.45 + ay * 0.45 + az * 0.7 - i.at;
    float far = length(l);
    l /= far;
    float lamp = saturate(1 - far * far / 3.6);
    float3 h = normalize(l + normalize(eye - i.at));
    float3 lit = base * (float3(0.22, 0.25, 0.33) * (0.7 + 0.3 * dot(n, ay)) + float3(1.5, 1.42, 1.3) * lamp * saturate(dot(n, l)));
    lit += min(base.r, min(base.g, base.b)) * lamp * 1.4 * pow(saturate(dot(n, h)), 24); // grey metal shines, rust does not
    return float4(gamma > 0 ? pow(saturate(lit), 1 / 2.2) : lit, 1);
}
)";

struct Constants {
    float world[16], viewProj[16], color[4], eye[3], textured, gamma, opacity = 1.0f, pad[2];
};

template <class T> void rel(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

struct Asset {
    XrUuidEXT id{};
    glb::Model model; // the vertices, indices and pictures are dropped once the GPU has them
    ID3D11Buffer *vertices = nullptr, *indices = nullptr;
    std::vector<ID3D11ShaderResourceView*> images;
    std::vector<int> animated; // the runtime's node states, in order: our node, -1 = not in the file
    float centre[3] = {}, radius = 0.0f; // a ball around it, in the model's space
    std::vector<float> nodeAt; // per node, the middle of what it and its children draw (x, y, z; model space; the preview's lines)
    std::vector<uint32_t> nodePoints; // how many points that middle is of
    bool ok = false;
    ~Asset() {
        rel(vertices);
        rel(indices);
        for (auto*& i : images) rel(i);
    }
};

struct Model {
    XrRenderModelEXT handle = XR_NULL_HANDLE;
    XrSpace space = XR_NULL_HANDLE;
    Asset* asset = nullptr;
    int hand = -1; // 0 left, 1 right (the preview)
    int said = -1; // what the log last heard about it
};

#define BVR_MODEL_PROCS(X)                                                                                             \
    X(xrEnumerateInteractionRenderModelIdsEXT)                                                                         \
    X(xrCreateRenderModelEXT)                                                                                          \
    X(xrDestroyRenderModelEXT)                                                                                         \
    X(xrGetRenderModelPropertiesEXT)                                                                                   \
    X(xrCreateRenderModelSpaceEXT)                                                                                     \
    X(xrCreateRenderModelAssetEXT)                                                                                     \
    X(xrDestroyRenderModelAssetEXT)                                                                                    \
    X(xrGetRenderModelAssetDataEXT)                                                                                    \
    X(xrGetRenderModelAssetPropertiesEXT)                                                                              \
    X(xrGetRenderModelStateEXT)
#define X(name) PFN_##name p_##name = nullptr;
BVR_MODEL_PROCS(X)
#undef X
PFN_xrGetRenderModelPoseTopLevelUserPathEXT p_xrGetRenderModelPoseTopLevelUserPathEXT = nullptr; // optional: which hand
XrInstance g_instance = XR_NULL_HANDLE;
XrSession g_session = XR_NULL_HANDLE; // the preview's
int64_t g_format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; // the eye swapchains' once draw() has run: the pictures are made for it

bool g_have = false;  // the runtime has the extension
bool g_stale = true;  // the list of models must be read again
uint64_t g_nextTryMs = 0;
std::vector<Model> g_models;
std::vector<std::unique_ptr<Asset>> g_assets;

XrSwapchain g_swapchain = XR_NULL_HANDLE;
std::vector<XrSwapchainImageD3D11KHR> g_images;
ID3D11Texture2D *g_color = nullptr, *g_depthTex = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
ID3D11DepthStencilView* g_dsv = nullptr;
ID3D11VertexShader* g_vs = nullptr;
ID3D11PixelShader *g_ps = nullptr, *g_standPs = nullptr;
ID3D11InputLayout* g_layout = nullptr;
ID3D11Buffer* g_constants = nullptr;
ID3D11SamplerState* g_sampler = nullptr;
ID3D11RasterizerState* g_raster = nullptr;
ID3D11DepthStencilState* g_depth = nullptr;
bool g_failed = false; // the GPU side could not be made: not tried again in this session

XrCompositionLayerQuad g_layers[kMaxShown][2]; // by controller and eye

bool srgb(int64_t format) { return format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; }

bool make_pipeline(ID3D11Device* device);

bool make_gpu(const Frame& f) {
    if (g_rtv) return true;
    if (g_failed) return false;
    g_failed = true; // until all of it is there
    XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO}; // a row per controller, a column per eye
    sci.usageFlags = XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    sci.format = f.format;
    sci.sampleCount = sci.faceCount = sci.arraySize = sci.mipCount = 1;
    sci.width = kTile * 2;
    sci.height = kTile * kMaxShown;
    uint32_t count = 0;
    if (XR_FAILED(xrCreateSwapchain(f.session, &sci, &g_swapchain))) {
        g_swapchain = XR_NULL_HANDLE;
        BVR_LOG("xr: controller models: no swapchain (%ux%u)", sci.width, sci.height);
        return false;
    }
    xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr);
    g_images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
    if (XR_FAILED(xrEnumerateSwapchainImages(g_swapchain, count, &count,
                                             reinterpret_cast<XrSwapchainImageBaseHeader*>(g_images.data()))))
        return false;

    D3D11_TEXTURE2D_DESC td{};
    td.Width = sci.width;
    td.Height = sci.height;
    td.MipLevels = td.ArraySize = 1;
    td.Format = static_cast<DXGI_FORMAT>(f.format);
    td.SampleDesc.Count = kSamples;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    bool ok = SUCCEEDED(f.device->CreateTexture2D(&td, nullptr, &g_color)) &&
              SUCCEEDED(f.device->CreateRenderTargetView(g_color, nullptr, &g_rtv));
    td.Format = DXGI_FORMAT_D32_FLOAT;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ok = ok && SUCCEEDED(f.device->CreateTexture2D(&td, nullptr, &g_depthTex)) &&
         SUCCEEDED(f.device->CreateDepthStencilView(g_depthTex, nullptr, &g_dsv));

    ok = ok && make_pipeline(f.device);
    if (!ok) BVR_LOG("xr: controller models: the GPU side could not be made");
    g_failed = !ok;
    return ok;
}

// The shaders and states, shared by the quads and the preview; kept until release().
bool make_pipeline(ID3D11Device* device) {
    if (g_depth) return true;
    rel(g_vs), rel(g_ps), rel(g_standPs), rel(g_layout), rel(g_constants), rel(g_sampler), rel(g_raster); // a half-made one
    bool ok = true;
    ID3DBlob *vs = nullptr, *ps = nullptr, *standPs = nullptr, *why = nullptr;
    ok = ok && SUCCEEDED(D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vs, &why)) &&
         SUCCEEDED(D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &ps, &why)) &&
         SUCCEEDED(D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "stand", "ps_4_0", 0, 0, &standPs, &why));
    if (why) BVR_LOG("xr: controller models: shader: %s", static_cast<const char*>(why->GetBufferPointer()));
    const D3D11_INPUT_ELEMENT_DESC layout[3] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_ANISOTROPIC;
    sd.MaxAnisotropy = 8;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    rd.MultisampleEnable = TRUE;
    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = TRUE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dd.DepthFunc = D3D11_COMPARISON_LESS;
    ok = ok && SUCCEEDED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &g_vs)) &&
         SUCCEEDED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &g_ps)) &&
         SUCCEEDED(device->CreatePixelShader(standPs->GetBufferPointer(), standPs->GetBufferSize(), nullptr, &g_standPs)) &&
         SUCCEEDED(device->CreateInputLayout(layout, 3, vs->GetBufferPointer(), vs->GetBufferSize(), &g_layout)) &&
         SUCCEEDED(device->CreateBuffer(&bd, nullptr, &g_constants)) &&
         SUCCEEDED(device->CreateSamplerState(&sd, &g_sampler)) &&
         SUCCEEDED(device->CreateRasterizerState(&rd, &g_raster)) &&
         SUCCEEDED(device->CreateDepthStencilState(&dd, &g_depth));
    rel(vs);
    rel(ps);
    rel(standPs);
    rel(why);
    return ok;
}

ID3D11ShaderResourceView* make_image(const Frame& f, const std::vector<uint8_t>& file, bool isSrgb) {
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (file.empty() || !room_codec::decode_picture(file.data(), file.size(), &w, &h, rgba)) return nullptr;
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w;
    td.Height = h;
    td.ArraySize = 1;
    td.Format = isSrgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ID3D11Texture2D* tex = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    if (SUCCEEDED(f.device->CreateTexture2D(&td, nullptr, &tex)) && SUCCEEDED(f.device->CreateShaderResourceView(tex, nullptr, &srv))) {
        f.context->UpdateSubresource(tex, 0, nullptr, rgba.data(), w * 4, 0);
        f.context->GenerateMips(srv);
    }
    rel(tex);
    return srv;
}

ID3D11Buffer* make_buffer(const Frame& f, UINT bind, const void* data, size_t bytes) {
    D3D11_BUFFER_DESC bd{static_cast<UINT>(bytes), D3D11_USAGE_IMMUTABLE, bind, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA sd{data, 0, 0};
    ID3D11Buffer* b = nullptr;
    f.device->CreateBuffer(&bd, &sd, &b);
    return b;
}

void apply(const float m[16], const float p[3], float out[3]) {
    for (int r = 0; r < 3; ++r) out[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r];
}

// The ball around the model with its parts at rest.
void measure(Asset& a) {
    std::vector<float> points;
    a.nodeAt.assign(a.model.nodes.size() * 3, 0.0f);
    a.nodePoints.assign(a.model.nodes.size(), 0);
    for (const glb::Primitive& p : a.model.primitives) {
        float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, next[16];
        for (int n = p.node; n >= 0; n = a.model.nodes[n].parent) {
            glb::multiply(a.model.nodes[n].local, world, next);
            memcpy(world, next, sizeof world);
        }
        for (uint32_t i = 0; i < p.indexCount; ++i) {
            float at[3];
            apply(world, a.model.vertices[a.model.indices[p.firstIndex + i]].pos, at);
            points.insert(points.end(), at, at + 3);
            for (int n = p.node; n >= 0; n = a.model.nodes[n].parent) {
                for (int k = 0; k < 3; ++k) a.nodeAt[n * 3 + k] += at[k];
                ++a.nodePoints[n];
            }
        }
    }
    for (size_t n = 0; n < a.nodePoints.size(); ++n)
        for (int k = 0; k < 3 && a.nodePoints[n]; ++k) a.nodeAt[n * 3 + k] /= static_cast<float>(a.nodePoints[n]);
    for (size_t n = 0; n < a.nodePoints.size(); ++n) { // an empty node (our own models' anchors) stands where it is
        if (a.nodePoints[n]) continue;
        float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, next[16];
        for (int i = static_cast<int>(n); i >= 0; i = a.model.nodes[i].parent) {
            glb::multiply(a.model.nodes[i].local, world, next);
            memcpy(world, next, sizeof world);
        }
        memcpy(&a.nodeAt[n * 3], world + 12, 3 * sizeof(float));
        a.nodePoints[n] = 1;
    }
    if (points.empty()) return;
    float lo[3], hi[3];
    memcpy(lo, points.data(), sizeof lo);
    memcpy(hi, points.data(), sizeof hi);
    for (size_t i = 0; i < points.size(); ++i) {
        lo[i % 3] = (std::min)(lo[i % 3], points[i]);
        hi[i % 3] = (std::max)(hi[i % 3], points[i]);
    }
    for (int i = 0; i < 3; ++i) a.centre[i] = (lo[i] + hi[i]) * 0.5f;
    for (size_t i = 0; i < points.size(); i += 3)
        a.radius = (std::max)(a.radius, hypotf(hypotf(points[i] - a.centre[0], points[i + 1] - a.centre[1]), points[i + 2] - a.centre[2]));
}

void upload(const Frame& f, Asset& a, const char* source);

// The file of `model`, read once per session and kind of controller.
Asset* load_asset(const Frame& f, XrRenderModelEXT model) {
    const XrRenderModelPropertiesGetInfoEXT pgi{XR_TYPE_RENDER_MODEL_PROPERTIES_GET_INFO_EXT};
    XrRenderModelPropertiesEXT props{XR_TYPE_RENDER_MODEL_PROPERTIES_EXT};
    if (XR_FAILED(p_xrGetRenderModelPropertiesEXT(model, &pgi, &props))) return nullptr;
    for (auto& a : g_assets)
        if (memcmp(&a->id, &props.cacheId, sizeof a->id) == 0) return a.get();

    g_assets.push_back(std::make_unique<Asset>()); // kept when it fails too: one try and one line in the log
    Asset& a = *g_assets.back();
    a.id = props.cacheId;
    XrRenderModelAssetCreateInfoEXT ci{XR_TYPE_RENDER_MODEL_ASSET_CREATE_INFO_EXT};
    ci.cacheId = props.cacheId;
    XrRenderModelAssetEXT asset = XR_NULL_HANDLE;
    XrResult r = p_xrCreateRenderModelAssetEXT(f.session, &ci, &asset);
    if (XR_FAILED(r)) {
        BVR_LOG("xr: controller models: no file for a model (%d)", static_cast<int>(r));
        return &a;
    }
    const XrRenderModelAssetDataGetInfoEXT dgi{XR_TYPE_RENDER_MODEL_ASSET_DATA_GET_INFO_EXT};
    XrRenderModelAssetDataEXT data{XR_TYPE_RENDER_MODEL_ASSET_DATA_EXT};
    r = p_xrGetRenderModelAssetDataEXT(asset, &dgi, &data);
    std::vector<uint8_t> file(XR_SUCCEEDED(r) ? data.bufferCountOutput : 0);
    data.bufferCapacityInput = static_cast<uint32_t>(file.size());
    data.buffer = file.data();
    if (!file.empty()) r = p_xrGetRenderModelAssetDataEXT(asset, &dgi, &data);
    const XrRenderModelAssetPropertiesGetInfoEXT ngi{XR_TYPE_RENDER_MODEL_ASSET_PROPERTIES_GET_INFO_EXT};
    std::vector<XrRenderModelAssetNodePropertiesEXT> names(props.animatableNodeCount);
    XrRenderModelAssetPropertiesEXT np{XR_TYPE_RENDER_MODEL_ASSET_PROPERTIES_EXT};
    np.nodePropertyCount = props.animatableNodeCount;
    np.nodeProperties = names.data();
    if (names.empty() || XR_FAILED(p_xrGetRenderModelAssetPropertiesEXT(asset, &ngi, &np))) names.clear();
    p_xrDestroyRenderModelAssetEXT(asset);

    std::string error = "the runtime gave no file";
    if (XR_FAILED(r) || file.empty() || !glb::parse(file.data(), file.size(), a.model, error)) {
        BVR_LOG("xr: controller models: a model of %zu bytes was refused: %s (%d)", file.size(), error.c_str(), static_cast<int>(r));
        return &a;
    }
    for (const auto& n : names) {
        int at = -1;
        for (size_t i = 0; i < a.model.nodes.size() && at < 0; ++i)
            if (a.model.nodes[i].name == n.uniqueName) at = static_cast<int>(i);
        a.animated.push_back(at);
    }
    upload(f, a, "from the runtime");
    BVR_LOG("xr: controller model file: %zu bytes", file.size());
    return &a;
}

// The model's buffers and pictures to the GPU; its vertices, indices and pictures are dropped after.
void upload(const Frame& f, Asset& a, const char* source) {
    glb::Model& m = a.model;
    a.vertices = make_buffer(f, D3D11_BIND_VERTEX_BUFFER, m.vertices.data(), m.vertices.size() * sizeof(glb::Vertex));
    a.indices = make_buffer(f, D3D11_BIND_INDEX_BUFFER, m.indices.data(), m.indices.size() * sizeof(uint32_t));
    std::vector<bool> used(m.images.size(), false); // a controller brings normal and roughness maps as well
    for (const auto& p : m.primitives)
        if (p.image >= 0) used[p.image] = true;
    for (size_t i = 0; i < m.images.size(); ++i) a.images.push_back(used[i] ? make_image(f, m.images[i], srgb(f.format)) : nullptr);
    measure(a);
    a.ok = a.vertices && a.indices && a.radius > 0.0f;
    BVR_LOG("xr: controller model ready (%s): %zu vertices, %zu meshes, %zu moving parts", source, m.vertices.size(),
            m.primitives.size(), a.animated.size());
    m.vertices = {};
    m.indices = {};
    m.images = {};
}

void forget_models() {
    for (Model& m : g_models) {
        if (m.space != XR_NULL_HANDLE) xrDestroySpace(m.space);
        if (m.handle != XR_NULL_HANDLE) p_xrDestroyRenderModelEXT(m.handle);
    }
    g_models.clear();
}

// Our own model (builtin_controller.h), one per hand, while the runtime offers none.
std::unique_ptr<Asset> g_builtin[2];
bool g_usingBuiltin = false;
int g_saidSource = -1; // what the log last heard: 0 the runtime's models, 1 ours

// Reads a .glb beside the mod DLL.
bool read_model(const wchar_t* name, glb::Model& model) {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&read_model), &self))
        return false;
    wchar_t path[MAX_PATH];
    if (!GetModuleFileNameW(self, path, MAX_PATH)) return false;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return false;
    wcscpy_s(slash + 1, path + MAX_PATH - slash - 1, name);
    const HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    std::vector<uint8_t> file;
    DWORD got = 0;
    if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart < (16 << 20)) {
        file.resize(static_cast<size_t>(size.QuadPart));
        if (!ReadFile(h, file.data(), static_cast<DWORD>(file.size()), &got, nullptr) || got != file.size()) file.clear();
    }
    CloseHandle(h);
    std::string error = "unreadable";
    if (file.empty() || !glb::parse(file.data(), file.size(), model, error)) {
        BVR_LOG("xr: controller models: %ls refused: %s", path, error.c_str());
        model = glb::Model{};
        return false;
    }
    return true;
}

// controller_left.glb / controller_right.glb (assets/models/controllers, CC BY-SA 4.0): the better model.
bool load_file(const Frame& f, Asset& a, int hand) {
    if (!read_model(hand ? L"controller_right.glb" : L"controller_left.glb", a.model)) return false;
    upload(f, a, "file");
    return a.ok;
}

void use_builtin(const Frame& f) {
    for (int hand = 0; hand < 2; ++hand) {
        if (!g_builtin[hand]) {
            g_builtin[hand] = std::make_unique<Asset>();
            try {
                if (!load_file(f, *g_builtin[hand], hand)) {
                    g_builtin[hand] = std::make_unique<Asset>(); // a refused file leaves nothing behind
                    g_builtin[hand]->model = builtin_controller::make(hand);
                    upload(f, *g_builtin[hand], "our own");
                }
            } catch (const std::bad_alloc&) {
                BVR_LOG("xr: controller models: not enough memory for our own model");
            }
        }
        Model m;
        m.asset = g_builtin[hand].get();
        m.hand = hand;
        g_models.push_back(m);
    }
    g_usingBuiltin = true;
    if (g_saidSource != 1) BVR_LOG("xr: controller models: the runtime offers none, drawing our own");
    g_saidSource = 1;
}

void refresh(const Frame& f) {
    const uint64_t now = GetTickCount64();
    // Ours stand in until the runtime has some: it is asked again every kRetryMs.
    if (!g_stale && ((!g_models.empty() && !(g_usingBuiltin && g_have)) || now < g_nextTryMs)) return;
    g_stale = false;
    g_nextTryMs = now + kRetryMs;
    forget_models();
    g_usingBuiltin = false;
    const XrInteractionRenderModelIdsEnumerateInfoEXT ei{XR_TYPE_INTERACTION_RENDER_MODEL_IDS_ENUMERATE_INFO_EXT};
    uint32_t n = 0;
    if (!g_have || XR_FAILED(p_xrEnumerateInteractionRenderModelIdsEXT(f.session, &ei, 0, &n, nullptr)) || !n)
        return use_builtin(f);
    std::vector<XrRenderModelIdEXT> ids(n, XR_NULL_RENDER_MODEL_ID_EXT);
    if (XR_FAILED(p_xrEnumerateInteractionRenderModelIdsEXT(f.session, &ei, n, &n, ids.data()))) return use_builtin(f);
    ids.resize(n);
    if (g_saidSource != 0) BVR_LOG("xr: controller models: the runtime's");
    g_saidSource = 0;
    for (size_t idIndex = 0; idIndex < ids.size(); ++idIndex) {
        const XrRenderModelIdEXT id = ids[idIndex];
        Model m;
        XrRenderModelCreateInfoEXT ci{XR_TYPE_RENDER_MODEL_CREATE_INFO_EXT};
        ci.renderModelId = id;
        XrResult r = p_xrCreateRenderModelEXT(f.session, &ci, &m.handle);
        if (XR_FAILED(r)) {
            static XrResult s_said = XR_SUCCESS;
            if (s_said != r) BVR_LOG("xr: controller models: the runtime refused a model (%d)", static_cast<int>(r));
            s_said = r;
            continue;
        }
        XrRenderModelSpaceCreateInfoEXT si{XR_TYPE_RENDER_MODEL_SPACE_CREATE_INFO_EXT};
        si.renderModel = m.handle;
        if (XR_FAILED(p_xrCreateRenderModelSpaceEXT(f.session, &si, &m.space))) m.space = XR_NULL_HANDLE;
        m.hand = ids.size() == 2 ? static_cast<int>(idIndex) : -1; // a runtime that cannot say: the order it gave
        if (p_xrGetRenderModelPoseTopLevelUserPathEXT) {
            XrPath hands[2] = {}, path = XR_NULL_PATH;
            xrStringToPath(g_instance, "/user/hand/left", &hands[0]);
            xrStringToPath(g_instance, "/user/hand/right", &hands[1]);
            XrInteractionRenderModelTopLevelUserPathGetInfoEXT ti{XR_TYPE_INTERACTION_RENDER_MODEL_TOP_LEVEL_USER_PATH_GET_INFO_EXT};
            ti.topLevelUserPathCount = 2;
            ti.topLevelUserPaths = hands;
            // Only a path that names a hand overrides the order: a runtime may answer with no path at all.
            if (XR_SUCCEEDED(p_xrGetRenderModelPoseTopLevelUserPathEXT(m.handle, &ti, &path)) &&
                (path == hands[0] || path == hands[1]))
                m.hand = path == hands[0] ? 0 : 1;
        }
        try {
            m.asset = load_asset(f, m.handle);
        } catch (const std::bad_alloc&) { // a 32-bit process next to the game's own textures: no models, no crash
            BVR_LOG("xr: controller models: not enough memory for a model");
        }
        g_models.push_back(m);
    }
    if (std::none_of(g_models.begin(), g_models.end(), [](const Model& m) { return m.asset && m.asset->ok; })) {
        forget_models(); // listed but unusable: ours, and the runtime is asked again later
        use_builtin(f);
    }
}

// What the pass touches, put back when it ends (the game's own frame goes on after it).
struct SavedState {
    ID3D11DeviceContext* ctx;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    ID3D11BlendState* blend = nullptr;
    FLOAT factor[4] = {};
    UINT mask = 0, stencil = 0, views = 1, stride = 0, offset = 0, indexOffset = 0;
    ID3D11DepthStencilState* depth = nullptr;
    ID3D11RasterizerState* raster = nullptr;
    D3D11_VIEWPORT view{};
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    ID3D11Buffer *vsCb = nullptr, *psCb = nullptr, *vertices = nullptr, *indices = nullptr;
    ID3D11ShaderResourceView* srv[2] = {};
    ID3D11SamplerState* sampler = nullptr;
    ID3D11InputLayout* layout = nullptr;
    DXGI_FORMAT indexFormat = DXGI_FORMAT_UNKNOWN;
    D3D11_PRIMITIVE_TOPOLOGY topology{};
    explicit SavedState(ID3D11DeviceContext* c) : ctx(c) {
        ctx->OMGetRenderTargets(1, &rtv, &dsv);
        ctx->OMGetBlendState(&blend, factor, &mask);
        ctx->OMGetDepthStencilState(&depth, &stencil);
        ctx->RSGetState(&raster);
        ctx->RSGetViewports(&views, &view);
        ctx->VSGetShader(&vs, nullptr, nullptr);
        ctx->PSGetShader(&ps, nullptr, nullptr);
        ctx->VSGetConstantBuffers(0, 1, &vsCb);
        ctx->PSGetConstantBuffers(0, 1, &psCb);
        ctx->PSGetShaderResources(0, 2, srv);
        ctx->PSGetSamplers(0, 1, &sampler);
        ctx->IAGetInputLayout(&layout);
        ctx->IAGetPrimitiveTopology(&topology);
        ctx->IAGetVertexBuffers(0, 1, &vertices, &stride, &offset);
        ctx->IAGetIndexBuffer(&indices, &indexFormat, &indexOffset);
    }
    ~SavedState() {
        ctx->OMSetRenderTargets(1, &rtv, dsv);
        ctx->OMSetBlendState(blend, factor, mask);
        ctx->OMSetDepthStencilState(depth, stencil);
        ctx->RSSetState(raster);
        if (views) ctx->RSSetViewports(1, &view);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, &vsCb);
        ctx->PSSetConstantBuffers(0, 1, &psCb);
        ctx->PSSetShaderResources(0, 2, srv);
        ctx->PSSetSamplers(0, 1, &sampler);
        ctx->IASetInputLayout(layout);
        ctx->IASetPrimitiveTopology(topology);
        ctx->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
        ctx->IASetIndexBuffer(indices, indexFormat, indexOffset);
        rel(rtv), rel(dsv), rel(blend), rel(depth), rel(raster), rel(vs), rel(ps), rel(vsCb), rel(psCb), rel(srv[0]), rel(srv[1]);
        rel(sampler), rel(layout), rel(vertices), rel(indices);
    }
};

void pose_matrix(const XrPosef& p, float out[16]) {
    const float q[4] = {p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w};
    const float t[3] = {p.position.x, p.position.y, p.position.z}, s[3] = {1, 1, 1};
    glb::compose(q, t, s, out);
}

void view_projection(const XrView& v, float out[16]) {
    float eye[16], view[16];
    pose_matrix(v.pose, eye);
    for (int c = 0; c < 3; ++c) // a rigid transform's inverse
        for (int r = 0; r < 4; ++r) view[c * 4 + r] = r < 3 ? eye[r * 4 + c] : 0.0f;
    for (int r = 0; r < 3; ++r)
        view[12 + r] = -(eye[r * 4] * eye[12] + eye[r * 4 + 1] * eye[13] + eye[r * 4 + 2] * eye[14]);
    view[15] = 1.0f;
    const float l = tanf(v.fov.angleLeft), r = tanf(v.fov.angleRight), u = tanf(v.fov.angleUp), d = tanf(v.fov.angleDown);
    const float proj[16] = {2 / (r - l), 0, 0, 0, 0, 2 / (u - d), 0, 0, (r + l) / (r - l), (u + d) / (u - d),
                            -kFar / (kFar - kNear), -1, 0, 0, -kFar * kNear / (kFar - kNear), 0};
    glb::multiply(proj, view, out);
}

struct Part { // one mesh to draw
    const Asset* asset;
    const glb::Primitive* mesh;
    float world[16];
};

struct Ball { // where a controller is, in the layer's space
    float at[3], radius;
};

// SteamVR leaves a sleeping controller's model placed where it was last seen, which can be at the player's face; its pose
// action goes inactive. By distance, because the runtime's list is in no order of hands.
// shortcut: a sleeping controller this close to a held one is still drawn, ask the runtime for each model's hand if that shows.
constexpr float kHeldM = 0.25f; // a model's origin to its grip, and what the hand moves between the two readings

bool held(const XrVector3f& model) {
    for (int hand = 0; hand < 2; ++hand) {
        HeadPose grip{};
        if (get_hand_pose_raw(hand, false, grip) &&
            hypotf(hypotf(grip.px - model.x, grip.py - model.y), grip.pz - model.z) < kHeldM)
            return true;
    }
    return false;
}

void collect(const Frame& f, Model& m, std::vector<Part>& parts, std::vector<Ball>& balls) {
    if (!m.asset || !m.asset->ok) return; // load_asset said why
    XrSpaceLocation at{XR_TYPE_SPACE_LOCATION};
    constexpr XrSpaceLocationFlags kValid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    XrResult located = m.space == XR_NULL_HANDLE ? XR_ERROR_HANDLE_INVALID : xrLocateSpace(m.space, f.space, f.time, &at);
    HeadPose grip{};
    if (!m.handle && m.hand >= 0 && get_hand_pose_raw(m.hand, false, grip)) { // ours sits on the grip pose (LOCAL, the layers' space)
        at.pose = {{grip.qx, grip.qy, grip.qz, grip.qw}, {grip.px, grip.py, grip.pz}};
        at.locationFlags = kValid;
        located = XR_SUCCESS;
    }
    const bool placed = XR_SUCCEEDED(located) && (at.locationFlags & kValid) == kValid;
    if (!placed) {
        if (m.said != 0)
            BVR_LOG("xr: controller model %zu not drawn: the runtime does not place it (result %d, flags 0x%x)",
                    static_cast<size_t>(&m - g_models.data()), static_cast<int>(located), static_cast<unsigned>(at.locationFlags));
        m.said = 0;
        return;
    }
    if (m.handle && !held(at.pose.position)) {
        if (m.said != 2)
            BVR_LOG("xr: controller model %zu not drawn: no active hand at %.2f %.2f %.2f (asleep)",
                    static_cast<size_t>(&m - g_models.data()), at.pose.position.x, at.pose.position.y, at.pose.position.z);
        m.said = 2;
        return;
    }
    float root[16];
    pose_matrix(at.pose, root);

    const Asset& a = *m.asset;
    const size_t nodes = a.model.nodes.size();
    std::vector<XrRenderModelNodeStateEXT> states(a.animated.size());
    XrRenderModelStateGetInfoEXT gi{XR_TYPE_RENDER_MODEL_STATE_GET_INFO_EXT};
    gi.displayTime = f.time;
    XrRenderModelStateEXT st{XR_TYPE_RENDER_MODEL_STATE_EXT};
    st.nodeStateCount = static_cast<uint32_t>(states.size());
    st.nodeStates = states.data();
    std::vector<const XrRenderModelNodeStateEXT*> state(nodes, nullptr); // a moving part's, in place of its own transform
    const XrResult read = states.empty() ? XR_SUCCESS : p_xrGetRenderModelStateEXT(m.handle, &gi, &st);
    // A runtime hides a whole controller by not placing it, so a placed one with every part hidden has no states to go by
    // (SteamVR 2.19 with a Steam Frame): its parts stay where the file has them.
    const size_t shown = static_cast<size_t>(
        std::count_if(states.begin(), states.end(), [](const XrRenderModelNodeStateEXT& n) { return n.isVisible == XR_TRUE; }));
    if (XR_SUCCEEDED(read) && shown)
        for (size_t i = 0; i < states.size(); ++i)
            if (a.animated[i] >= 0) state[a.animated[i]] = &states[i];
    if (m.said != 1) {
        BVR_LOG("xr: controller model %zu placed at %.2f %.2f %.2f, %zu of %zu moving parts shown (result %d)",
                static_cast<size_t>(&m - g_models.data()), at.pose.position.x, at.pose.position.y, at.pose.position.z, shown,
                states.size(), static_cast<int>(read));
        m.said = 1;
    }

    const size_t before = parts.size();
    for (const glb::Primitive& p : a.model.primitives) {
        Part part{&a, &p, {}};
        float world[16], local[16], next[16];
        const float one[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        memcpy(world, one, sizeof world);
        bool visible = true;
        for (int n = p.node; n >= 0 && visible; n = a.model.nodes[n].parent) {
            if (state[n]) {
                visible = state[n]->isVisible == XR_TRUE;
                pose_matrix(state[n]->nodePose, local);
            } else {
                visible = shown || a.model.nodes[n].name != "status"; // SteamVR's battery sticker, off unless asked for
                memcpy(local, a.model.nodes[n].local, sizeof local);
            }
            glb::multiply(local, world, next);
            memcpy(world, next, sizeof world);
        }
        if (!visible) continue;
        glb::multiply(root, world, part.world);
        parts.push_back(part);
    }
    if (parts.size() == before) return;
    Ball ball{{}, a.radius};
    apply(root, a.centre, ball.at);
    balls.push_back(ball);
}

// A window through the middle of `ball`, facing the head, that shows all of it to both eyes.
struct Window {
    XrPosef pose;
    float half; // metres
    XrView views[2]; // each eye looking straight at the window's plane, with the window as its edges
};

bool make_window(const Ball& ball, const XrView eyes[2], Window& w) {
    float z[3], away = 0.0f;
    const XrVector3f &l = eyes[0].pose.position, &r = eyes[1].pose.position;
    const float head[3] = {(l.x + r.x) * 0.5f, (l.y + r.y) * 0.5f, (l.z + r.z) * 0.5f};
    for (int i = 0; i < 3; ++i) z[i] = head[i] - ball.at[i], away += z[i] * z[i];
    away = sqrtf(away);
    if (away < ball.radius * 0.5f) return false; // the head is inside it
    for (float& v : z) v /= away;
    // Turned about up, then tilted, until its own z is `z`.
    const float yaw = atan2f(z[0], z[2]), pitch = -asinf(std::clamp(z[1], -1.0f, 1.0f));
    const float x[3] = {cosf(yaw), 0.0f, -sinf(yaw)}, y[3] = {sinf(yaw) * sinf(pitch), cosf(pitch), cosf(yaw) * sinf(pitch)};
    const float cy = cosf(yaw * 0.5f), sy = sinf(yaw * 0.5f), cp = cosf(pitch * 0.5f), sp = sinf(pitch * 0.5f);
    w.pose.orientation = {cy * sp, sy * cp, -sy * sp, cy * cp};
    w.pose.position = {ball.at[0], ball.at[1], ball.at[2]};
    const float d = (std::max)(away, ball.radius * 1.2f);
    w.half = 1.1f * ball.radius * d / sqrtf(d * d - ball.radius * ball.radius); // the ball's outline on the plane, and a margin
    for (int eye = 0; eye < 2; ++eye) {
        const XrVector3f& p = eyes[eye].pose.position;
        const float from[3] = {p.x - ball.at[0], p.y - ball.at[1], p.z - ball.at[2]};
        const float ex = from[0] * x[0] + from[1] * x[1] + from[2] * x[2], ey = from[0] * y[0] + from[1] * y[1] + from[2] * y[2],
                    ez = from[0] * z[0] + from[1] * z[1] + from[2] * z[2];
        if (ez <= kNear) return false;
        w.views[eye] = {XR_TYPE_VIEW};
        w.views[eye].pose = {w.pose.orientation, p};
        w.views[eye].fov = {atanf((-w.half - ex) / ez), atanf((w.half - ex) / ez), atanf((w.half - ey) / ez), atanf((-w.half - ey) / ez)};
    }
    return true;
}

void render(const Frame& f, const std::vector<Part>& parts, const std::vector<Window>& windows, ID3D11Texture2D* target) {
    ID3D11DeviceContext* c = f.context;
    SavedState saved(c);
    const float clear[4] = {};
    c->OMSetRenderTargets(1, &g_rtv, g_dsv);
    c->ClearRenderTargetView(g_rtv, clear);
    c->ClearDepthStencilView(g_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    c->OMSetDepthStencilState(g_depth, 0);
    c->RSSetState(g_raster);
    c->VSSetShader(g_vs, nullptr, 0);
    c->PSSetShader(g_ps, nullptr, 0);
    c->VSSetConstantBuffers(0, 1, &g_constants);
    c->PSSetConstantBuffers(0, 1, &g_constants);
    c->PSSetSamplers(0, 1, &g_sampler);
    c->IASetInputLayout(g_layout);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (uint32_t i = 0; i < windows.size() * 2; ++i) {
        const XrView& view = windows[i / 2].views[i % 2];
        const D3D11_VIEWPORT vp{static_cast<float>(i % 2 * kTile), static_cast<float>(i / 2 * kTile), static_cast<float>(kTile), static_cast<float>(kTile), 0, 1};
        c->RSSetViewports(1, &vp);
        Constants k{};
        view_projection(view, k.viewProj);
        memcpy(k.eye, &view.pose.position, sizeof k.eye);
        k.gamma = srgb(f.format) ? 0.0f : 1.0f;
        k.opacity = f.opacity;
        for (const Part& p : parts) {
            ID3D11ShaderResourceView* image = p.mesh->image >= 0 ? p.asset->images[p.mesh->image] : nullptr;
            memcpy(k.world, p.world, sizeof k.world);
            memcpy(k.color, p.mesh->color, sizeof k.color);
            k.textured = image ? 1.0f : 0.0f;
            c->UpdateSubresource(g_constants, 0, nullptr, &k, 0, 0);
            const UINT stride = sizeof(glb::Vertex), offset = 0;
            c->IASetVertexBuffers(0, 1, &p.asset->vertices, &stride, &offset);
            c->IASetIndexBuffer(p.asset->indices, DXGI_FORMAT_R32_UINT, 0);
            c->PSSetShaderResources(0, 1, &image);
            c->DrawIndexed(p.mesh->indexCount, p.mesh->firstIndex, 0);
        }
    }
    c->ResolveSubresource(target, 0, g_color, 0, static_cast<DXGI_FORMAT>(f.format));
}

// ---- Issue #78: a model that stands in the room ----
constexpr uint32_t kStandW = 1536, kStandH = 576; // one eye's picture at most: a metre at arm's length needs no more
constexpr uint64_t kStandLeaseMs = 100, kStandKeepMs = 3000; // shown this long after the last ask; its memory is kept this long

struct Standing {
    std::wstring file;
    XrPosef pose{};
    float widthM = 0.0f;
    uint64_t askedMs = 0;
    bool missing = false; // no file, or no GPU memory: not tried again in this session
    ID3D11Buffer *vertices = nullptr, *indices = nullptr;
    ID3D11ShaderResourceView* images[2] = {};
    UINT indexCount = 0;
    float low[3] = {}, high[3] = {}; // the model's box
    XrSwapchain swapchain = XR_NULL_HANDLE; // an eye beside the other
    std::vector<XrSwapchainImageD3D11KHR> targets;
    ID3D11Texture2D *color = nullptr, *depth = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
} g_stand;
XrCompositionLayerQuad g_standLayers[2];

void free_standing() {
    Standing& s = g_stand;
    if (s.swapchain != XR_NULL_HANDLE) xrDestroySwapchain(s.swapchain);
    s.swapchain = XR_NULL_HANDLE;
    s.targets.clear();
    rel(s.vertices), rel(s.indices), rel(s.images[0]), rel(s.images[1]), rel(s.rtv), rel(s.dsv), rel(s.color), rel(s.depth);
}

bool make_standing(const Frame& f) {
    Standing& s = g_stand;
    if (s.swapchain != XR_NULL_HANDLE) return true;
    glb::Model m;
    if (!read_model(s.file.c_str(), m) || m.vertices.empty() || m.images.size() < 2) return false;
    for (int k = 0; k < 3; ++k) s.low[k] = s.high[k] = m.vertices[0].pos[k];
    for (const glb::Vertex& v : m.vertices)
        for (int k = 0; k < 3; ++k) s.low[k] = (std::min)(s.low[k], v.pos[k]), s.high[k] = (std::max)(s.high[k], v.pos[k]);
    if (s.high[0] <= s.low[0]) return false;
    s.vertices = make_buffer(f, D3D11_BIND_VERTEX_BUFFER, m.vertices.data(), m.vertices.size() * sizeof(glb::Vertex));
    s.indices = make_buffer(f, D3D11_BIND_INDEX_BUFFER, m.indices.data(), m.indices.size() * sizeof(uint32_t));
    s.indexCount = static_cast<UINT>(m.indices.size());
    for (int i = 0; i < 2; ++i) s.images[i] = make_image(f, m.images[i], i == 0);
    if (!s.vertices || !s.indices || !s.images[0] || !s.images[1]) return false;

    D3D11_TEXTURE2D_DESC td{};
    td.Width = kStandW * 2;
    td.Height = kStandH;
    td.MipLevels = td.ArraySize = 1;
    td.Format = static_cast<DXGI_FORMAT>(f.format);
    td.SampleDesc.Count = kSamples;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(f.device->CreateTexture2D(&td, nullptr, &s.color)) || FAILED(f.device->CreateRenderTargetView(s.color, nullptr, &s.rtv)))
        return false;
    td.Format = DXGI_FORMAT_D32_FLOAT;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(f.device->CreateTexture2D(&td, nullptr, &s.depth)) || FAILED(f.device->CreateDepthStencilView(s.depth, nullptr, &s.dsv)))
        return false;

    XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sci.usageFlags = XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    sci.format = f.format;
    sci.sampleCount = sci.faceCount = sci.arraySize = sci.mipCount = 1;
    sci.width = kStandW * 2;
    sci.height = kStandH;
    if (XR_FAILED(xrCreateSwapchain(f.session, &sci, &s.swapchain))) {
        s.swapchain = XR_NULL_HANDLE;
        return false;
    }
    uint32_t count = 0;
    xrEnumerateSwapchainImages(s.swapchain, 0, &count, nullptr);
    s.targets.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
    return count && XR_SUCCEEDED(xrEnumerateSwapchainImages(s.swapchain, count, &count,
                                                            reinterpret_cast<XrSwapchainImageBaseHeader*>(s.targets.data())));
}

// The part of the model's own plane (z = 0) that its box covers from both eyes, in metres. False = seen from behind or from
// inside it.
bool standing_window(const float eyes[2][3], float scale, float& l, float& r, float& d, float& u) {
    l = d = 1e9f, r = u = -1e9f;
    for (int e = 0; e < 2; ++e)
        for (int i = 0; i < 8; ++i) {
            const float x = (i & 1 ? g_stand.high : g_stand.low)[0] * scale, y = (i & 2 ? g_stand.high : g_stand.low)[1] * scale,
                        z = (i & 4 ? g_stand.high : g_stand.low)[2] * scale;
            if (eyes[e][2] < kNear || eyes[e][2] - z < kNear) return false;
            const float t = eyes[e][2] / (eyes[e][2] - z);
            const float px = eyes[e][0] + (x - eyes[e][0]) * t, py = eyes[e][1] + (y - eyes[e][1]) * t;
            l = (std::min)(l, px), r = (std::max)(r, px), d = (std::min)(d, py), u = (std::max)(u, py);
        }
    constexpr float kMargin = 0.01f, kMost = 4.0f; // past that the picture would be too coarse to show
    l -= kMargin, d -= kMargin, r += kMargin, u += kMargin;
    return r - l < kMost && u - d < kMost;
}

void render_standing(const Frame& f, const XrView views[2], float scale, uint32_t w, uint32_t h, ID3D11Texture2D* target) {
    Standing& s = g_stand;
    ID3D11DeviceContext* c = f.context;
    SavedState saved(c);
    const float clear[4] = {};
    c->OMSetRenderTargets(1, &s.rtv, s.dsv);
    c->ClearRenderTargetView(s.rtv, clear);
    c->ClearDepthStencilView(s.dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    c->OMSetDepthStencilState(g_depth, 0);
    c->RSSetState(g_raster);
    c->VSSetShader(g_vs, nullptr, 0);
    c->PSSetShader(g_standPs, nullptr, 0);
    c->VSSetConstantBuffers(0, 1, &g_constants);
    c->PSSetConstantBuffers(0, 1, &g_constants);
    c->PSSetSamplers(0, 1, &g_sampler);
    c->PSSetShaderResources(0, 2, s.images);
    c->IASetInputLayout(g_layout);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const UINT stride = sizeof(glb::Vertex), offset = 0;
    c->IASetVertexBuffers(0, 1, &s.vertices, &stride, &offset);
    c->IASetIndexBuffer(s.indices, DXGI_FORMAT_R32_UINT, 0);
    for (int e = 0; e < 2; ++e) {
        const D3D11_VIEWPORT vp{static_cast<float>(e * kStandW), 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
        c->RSSetViewports(1, &vp);
        Constants k{};
        const float q[4] = {s.pose.orientation.x, s.pose.orientation.y, s.pose.orientation.z, s.pose.orientation.w};
        const float t[3] = {s.pose.position.x, s.pose.position.y, s.pose.position.z}, size[3] = {scale, scale, scale};
        glb::compose(q, t, size, k.world);
        view_projection(views[e], k.viewProj);
        memcpy(k.eye, &views[e].pose.position, sizeof k.eye);
        k.gamma = srgb(f.format) ? 0.0f : 1.0f;
        c->UpdateSubresource(g_constants, 0, nullptr, &k, 0, 0);
        c->DrawIndexed(s.indexCount, 0, 0);
    }
    c->ResolveSubresource(target, 0, s.color, 0, static_cast<DXGI_FORMAT>(f.format));
}

// ---- Issue #79: the settings panel's still picture of both controllers ----
// Where the camera sits, per unit of distance, for the right controller (x mirrored for the left): above the controller,
// behind it and a little outside, as the player sees it held. Model space is the runtime's: +y up, -z ahead.
// ponytail: one fixed view; a runtime whose models face another way shows them turned. Tune here if one does.
constexpr float kViewFrom[3] = {0.35f, 0.8f, 0.5f};
constexpr float kViewTan = 0.5f; // the tangent of half the camera's field of view
// What a node's name holds when it is that control, lower case; the shortest match wins (the control's own node, not
// its touch or axis children). SteamVR and Meta name their parts differently, so each control has a few spellings.
struct PartNames {
    const char* part;
    const char* names[3];
};
constexpr PartNames kPartNames[] = {
    {"trigger", {"trigger", nullptr, nullptr}},          {"stick", {"thumbstick", "joystick", nullptr}},
    {"a", {"button_a", "a_button", "buttona"}},          {"b", {"button_b", "buttonb", nullptr}}, // "b_button_a" is A
    {"x", {"button_x", "x_button", "buttonx"}},          {"y", {"button_y", "y_button", "buttony"}},
    {"menu", {"menu", nullptr, nullptr}},                {"grip", {"grip", "squeeze", nullptr}},
    {"thumbrest", {"thumbrest", nullptr, nullptr}},
};

static_assert(std::size(kPartNames) == std::size(kPreviewParts)); // PreviewTune::part is in this order

PreviewTune g_pvTune;
constexpr PreviewTune kRuntimeTune{0.5f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, {{0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}}};
std::mutex g_pvMutex; // the picture: drawn on the present thread, freed from whichever thread sees it idle
ID3D11Texture2D *g_pvColor = nullptr, *g_pvDepthTex = nullptr, *g_pvResolved = nullptr;
ID3D11RenderTargetView* g_pvRtv = nullptr;
ID3D11DepthStencilView* g_pvDsv = nullptr;
ID3D11ShaderResourceView* g_pvSrv = nullptr;
uint32_t g_pvTile = 0;
uint64_t g_pvUsedMs = 0;

void preview_free() {
    rel(g_pvRtv), rel(g_pvDsv), rel(g_pvSrv), rel(g_pvColor), rel(g_pvDepthTex), rel(g_pvResolved);
    g_pvTile = 0;
}

bool preview_target(ID3D11Device* d, uint32_t tile) {
    if (g_pvSrv && g_pvTile == tile) return true;
    preview_free();
    D3D11_TEXTURE2D_DESC td{};
    td.Width = tile * 2;
    td.Height = static_cast<UINT>(tile * kPreviewTall);
    td.MipLevels = td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; // the panel's canvas is UNORM too: ImGui blends in gamma space
    td.SampleDesc.Count = kSamples;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    bool ok = SUCCEEDED(d->CreateTexture2D(&td, nullptr, &g_pvColor)) && SUCCEEDED(d->CreateRenderTargetView(g_pvColor, nullptr, &g_pvRtv));
    td.Format = DXGI_FORMAT_D32_FLOAT;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ok = ok && SUCCEEDED(d->CreateTexture2D(&td, nullptr, &g_pvDepthTex)) &&
         SUCCEEDED(d->CreateDepthStencilView(g_pvDepthTex, nullptr, &g_pvDsv));
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ok = ok && SUCCEEDED(d->CreateTexture2D(&td, nullptr, &g_pvResolved)) &&
         SUCCEEDED(d->CreateShaderResourceView(g_pvResolved, nullptr, &g_pvSrv));
    if (!ok) {
        BVR_LOG("xr: controller preview: no GPU memory for a %ux%u picture", td.Width, td.Height);
        preview_free();
        return false;
    }
    g_pvTile = tile;
    return true;
}

// A camera at `eye` looking at `at` with `up` up, and the projection: column-major, column vectors.
void look_at(const float eye[3], const float at[3], float out[16], const float up[3]) {
    float f[3], r[3], u[3];
    for (int i = 0; i < 3; ++i) f[i] = at[i] - eye[i];
    const float fl = hypotf(hypotf(f[0], f[1]), f[2]);
    for (float& v : f) v /= fl;
    r[0] = f[1] * up[2] - f[2] * up[1], r[1] = f[2] * up[0] - f[0] * up[2], r[2] = f[0] * up[1] - f[1] * up[0]; // f x up
    float rl = hypotf(hypotf(r[0], r[1]), r[2]);
    if (rl < 1e-4f) r[0] = 1.0f, r[1] = r[2] = 0.0f, rl = 1.0f; // looking straight along up
    r[0] /= rl, r[1] /= rl, r[2] /= rl;
    u[0] = r[1] * f[2] - r[2] * f[1], u[1] = r[2] * f[0] - r[0] * f[2], u[2] = r[0] * f[1] - r[1] * f[0];
    const float view[16] = {r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0,
                            -(r[0] * eye[0] + r[1] * eye[1] + r[2] * eye[2]), -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]),
                            f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2], 1};
    const float proj[16] = {1 / kViewTan, 0, 0, 0, 0, 1 / (kViewTan * kPreviewTall), 0, 0, 0, 1 / kPreviewTall - 1, -kFar / (kFar - kNear), -1,
                            0, 0, -kFar * kNear / (kFar - kNear), 0};
    glb::multiply(proj, view, out);
}

// The node standing for `part` in `a`, or -1.
int part_node(const Asset& a, const PartNames& p) {
    int best = -1;
    for (size_t n = 0; n < a.model.nodes.size(); ++n) {
        if (!a.nodePoints[n]) continue;
        std::string name = a.model.nodes[n].name;
        for (char& ch : name) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
        bool match = false;
        for (const char* want : p.names) match = match || (want && name.find(want) != std::string::npos);
        if (match && (best < 0 || name.size() < a.model.nodes[best].name.size())) best = static_cast<int>(n);
    }
    return best;
}

void preview_render(ID3D11DeviceContext* c, const Model* byHand[2], std::vector<Anchor>& anchors) {
    SavedState saved(c);
    const float clear[4] = {};
    c->OMSetRenderTargets(1, &g_pvRtv, g_pvDsv);
    c->ClearRenderTargetView(g_pvRtv, clear);
    c->ClearDepthStencilView(g_pvDsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    c->OMSetDepthStencilState(g_depth, 0);
    c->RSSetState(g_raster);
    c->VSSetShader(g_vs, nullptr, 0);
    c->PSSetShader(g_ps, nullptr, 0);
    c->VSSetConstantBuffers(0, 1, &g_constants);
    c->PSSetConstantBuffers(0, 1, &g_constants);
    c->PSSetSamplers(0, 1, &g_sampler);
    c->IASetInputLayout(g_layout);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const PreviewTune& t = g_usingBuiltin ? g_pvTune : kRuntimeTune;
    for (int hand = 0; hand < 2; ++hand) {
        if (!byHand[hand]) continue;
        const Asset& a = *byHand[hand]->asset;
        const D3D11_VIEWPORT vp{static_cast<float>(hand * g_pvTile), 0, static_cast<float>(g_pvTile), g_pvTile * kPreviewTall, 0, 1};
        c->RSSetViewports(1, &vp);
        Constants k{};
        const float away = 1.05f * a.radius / sinf(atanf(kViewTan));
        const float side = hand ? 1.0f : -1.0f, len = hypotf(hypotf(kViewFrom[0], kViewFrom[1]), kViewFrom[2]);
        for (int i = 0; i < 3; ++i) k.eye[i] = a.centre[i] + away * (i ? kViewFrom[i] : side * kViewFrom[0]) / len;
        // A model that marks its stick, two face buttons, trigger and grip (ours does) is shown face on, whatever way its file
        // turns it: from the trigger through the face, a little toward the head, the head up (grip to face).
        float up[3] = {0.0f, 1.0f, 0.0f}, target[3] = {a.centre[0], a.centre[1], a.centre[2]};
        const int ns = part_node(a, kPartNames[1]), nt = part_node(a, kPartNames[0]), ng = part_node(a, kPartNames[7]);
        int n1 = part_node(a, kPartNames[2]), n2 = part_node(a, kPartNames[3]); // A, B
        if (n1 < 0 || n2 < 0) n1 = part_node(a, kPartNames[4]), n2 = part_node(a, kPartNames[5]); // X, Y
        if (ns >= 0 && nt >= 0 && ng >= 0 && n1 >= 0 && n2 >= 0) {
            float face[3], view[3], head[3], vl = 0.0f, d = 0.0f, hl = 0.0f;
            for (int i = 0; i < 3; ++i) {
                face[i] = (a.nodeAt[ns * 3 + i] + a.nodeAt[n1 * 3 + i] + a.nodeAt[n2 * 3 + i]) / 3.0f;
                view[i] = face[i] - a.nodeAt[nt * 3 + i], vl += view[i] * view[i];
            }
            vl = sqrtf(vl);
            for (int i = 0; i < 3; ++i) view[i] /= vl, head[i] = face[i] - a.nodeAt[ng * 3 + i], d += head[i] * view[i];
            for (int i = 0; i < 3; ++i) head[i] -= d * view[i], hl += head[i] * head[i];
            hl = sqrtf(hl);
            if (vl > 1e-4f && hl > 1e-4f) {
                for (int i = 0; i < 3; ++i) up[i] = head[i] / hl;
                // Outward in the picture: the viewer's right for the right controller.
                const float out[3] = {side * (up[1] * view[2] - up[2] * view[1]), side * (up[2] * view[0] - up[0] * view[2]),
                                      side * (up[0] * view[1] - up[1] * view[0])};
                float el = 0.0f;
                for (int i = 0; i < 3; ++i) view[i] += t.tilt * up[i] + t.yaw * out[i], el += view[i] * view[i];
                el = sqrtf(el);
                const float cr = cosf(t.roll * 0.0174533f), sr = sinf(t.roll * 0.0174533f);
                for (int i = 0; i < 3; ++i) {
                    target[i] = face[i] - a.radius * (t.shiftX * out[i] + t.shiftY * up[i]); // the camera goes the other way
                    k.eye[i] = target[i] + t.distance * away * view[i] / el; // closer: the face fills it
                    up[i] = cr * up[i] - sr * out[i]; // the camera against the roll, so the model's head leans outward
                }
            }
        }
        look_at(k.eye, target, k.viewProj, up);
        k.gamma = 1.0f; // UNORM target
        for (const glb::Primitive& p : a.model.primitives) {
            float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, next[16];
            bool visible = true;
            for (int n = p.node; n >= 0 && visible; n = a.model.nodes[n].parent) {
                visible = a.model.nodes[n].name != "status"; // at rest, as collect() draws a model with no states
                glb::multiply(a.model.nodes[n].local, world, next);
                memcpy(world, next, sizeof world);
            }
            if (!visible) continue;
            ID3D11ShaderResourceView* image = p.image >= 0 ? a.images[p.image] : nullptr;
            memcpy(k.world, world, sizeof k.world);
            memcpy(k.color, p.color, sizeof k.color);
            if (!image) // an untextured dark shell (ours) reads black on the dark panel: lifted, here only
                for (int i = 0; i < 3; ++i) k.color[i] = (std::min)(1.0f, k.color[i] * t.brightness + 0.04f);
            k.textured = image ? 1.0f : 0.0f;
            c->UpdateSubresource(g_constants, 0, nullptr, &k, 0, 0);
            const UINT stride = sizeof(glb::Vertex), offset = 0;
            c->IASetVertexBuffers(0, 1, &a.vertices, &stride, &offset);
            c->IASetIndexBuffer(a.indices, DXGI_FORMAT_R32_UINT, 0);
            c->PSSetShaderResources(0, 1, &image);
            c->DrawIndexed(p.indexCount, p.firstIndex, 0);
        }
        for (const PartNames& part : kPartNames) {
            const int n = part_node(a, part);
            if (n < 0) continue;
            const float* at = &a.nodeAt[n * 3];
            const float* m = k.viewProj;
            const float x = m[0] * at[0] + m[4] * at[1] + m[8] * at[2] + m[12], y = m[1] * at[0] + m[5] * at[1] + m[9] * at[2] + m[13],
                        w = m[3] * at[0] + m[7] * at[1] + m[11] * at[2] + m[15];
            if (w <= 0.0f) continue;
            const float* off = t.part[&part - kPartNames];
            anchors.push_back({hand, part.part, (hand + 0.5f + 0.5f * x / w + (hand ? off[0] : -off[0])) * 0.5f,
                               0.5f - 0.5f * y / w + off[1] / kPreviewTall});
        }
    }
    c->ResolveSubresource(g_pvResolved, 0, g_pvColor, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
}

} // namespace

void set_instance(XrInstance instance) {
    g_have = true;
#define X(name)                                                                                                        \
    if (XR_FAILED(xrGetInstanceProcAddr(instance, #name, reinterpret_cast<PFN_xrVoidFunction*>(&p_##name)))) g_have = false;
    BVR_MODEL_PROCS(X)
#undef X
    g_instance = instance;
    if (XR_FAILED(xrGetInstanceProcAddr(instance, "xrGetRenderModelPoseTopLevelUserPathEXT",
                                        reinterpret_cast<PFN_xrVoidFunction*>(&p_xrGetRenderModelPoseTopLevelUserPathEXT))))
        p_xrGetRenderModelPoseTopLevelUserPathEXT = nullptr;
    BVR_LOG("xr: controller models %s", g_have ? "come from the runtime" : "unavailable: the runtime lacks a function");
}

void on_changed() { g_stale = true; }

uint32_t draw(const Frame& f, const XrCompositionLayerBaseHeader** out, uint32_t room) {
    if (g_failed || !f.device || !f.context || room < 2) return 0;
    g_session = f.session;
    g_format = f.format;
    refresh(f);
    static std::vector<Part> parts;
    static std::vector<Ball> balls;
    static std::vector<Window> windows;
    parts.clear();
    balls.clear();
    windows.clear();
    for (Model& m : g_models) collect(f, m, parts, balls);
    if (balls.empty() || !make_gpu(f)) return 0;

    XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};
    li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    li.displayTime = f.time;
    li.space = f.space;
    XrViewState vs{XR_TYPE_VIEW_STATE};
    XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    uint32_t n = 0;
    constexpr XrViewStateFlags kValid = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    if (XR_FAILED(xrLocateViews(f.session, &li, &vs, 2, &n, views)) || n != 2 || (vs.viewStateFlags & kValid) != kValid) return 0;
    // Fewer layers left than controllers (a busy menu): one window around all of them. Every window draws every part, so a
    // controller without a window of its own only showed where it crossed another's (2026-12-21, headset report).
    const auto fit = (std::min)(kMaxShown, room / 2);
    if (fit > 0 && balls.size() > static_cast<size_t>(fit)) {
        Ball all{{}, 0.0f};
        for (const Ball& b : balls)
            for (int i = 0; i < 3; ++i) all.at[i] += b.at[i] / static_cast<float>(balls.size());
        for (const Ball& b : balls) {
            const float dx = b.at[0] - all.at[0], dy = b.at[1] - all.at[1], dz = b.at[2] - all.at[2];
            all.radius = (std::max)(all.radius, sqrtf(dx * dx + dy * dy + dz * dz) + b.radius);
        }
        balls.assign(1, all);
    }
    for (const Ball& b : balls) {
        Window w;
        if (windows.size() < (std::min)(kMaxShown, room / 2) && make_window(b, views, w)) windows.push_back(w);
    }
    if (windows.empty()) return 0;

    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    uint32_t index = 0;
    if (XR_FAILED(xrAcquireSwapchainImage(g_swapchain, &ai, &index))) return 0;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = XR_INFINITE_DURATION;
    const bool ready = XR_SUCCEEDED(xrWaitSwapchainImage(g_swapchain, &wi)) && index < g_images.size();
    if (ready) render(f, parts, windows, g_images[index].texture);
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    if (XR_FAILED(xrReleaseSwapchainImage(g_swapchain, &ri)) || !ready) return 0;

    uint32_t count = 0;
    for (size_t i = 0; i < windows.size(); ++i)
        for (int eye = 0; eye < 2; ++eye) {
            XrCompositionLayerQuad& q = g_layers[i][eye];
            q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
            q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            q.space = f.space;
            q.eyeVisibility = eye ? XR_EYE_VISIBILITY_RIGHT : XR_EYE_VISIBILITY_LEFT;
            q.subImage.swapchain = g_swapchain;
            q.subImage.imageRect = {{static_cast<int32_t>(eye * kTile), static_cast<int32_t>(i * kTile)},
                                    {static_cast<int32_t>(kTile), static_cast<int32_t>(kTile)}};
            q.pose = windows[i].pose;
            q.size = {windows[i].half * 2.0f, windows[i].half * 2.0f};
            out[count++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&q);
        }
    return count;
}

bool stand(const wchar_t* file, const float pos[3], const float quat[4], float widthM, bool shown) {
    Standing& s = g_stand;
    if (s.missing) return false;
    s.file = file;
    s.pose = {{quat[0], quat[1], quat[2], quat[3]}, {pos[0], pos[1], pos[2]}};
    s.widthM = widthM;
    if (shown) s.askedMs = GetTickCount64();
    return true;
}

static uint32_t place_standing(const Frame& f, const XrCompositionLayerBaseHeader** out, uint32_t room, const char*& why) {
    Standing& s = g_stand;
    if (s.missing || !s.askedMs || !f.device || !f.context) return 0;
    const uint64_t age = GetTickCount64() - s.askedMs;
    if (age > kStandLeaseMs) {
        if (age > kStandKeepMs) free_standing(), s.askedMs = 0;
        return 0;
    }
    why = "no free layers";
    if (room < 2) return 0;
    why = "no file or no GPU memory";
    if (!make_standing(f) || !make_pipeline(f.device)) {
        free_standing();
        s.missing = true;
        return 0;
    }

    why = "no head pose";
    XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};
    li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    li.displayTime = f.time;
    li.space = f.space;
    XrViewState vs{XR_TYPE_VIEW_STATE};
    XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    uint32_t n = 0;
    constexpr XrViewStateFlags kValid = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    if (XR_FAILED(xrLocateViews(f.session, &li, &vs, 2, &n, views)) || n != 2 || (vs.viewStateFlags & kValid) != kValid) return 0;

    float axes[16], eyes[2][3], l, r, d, u;
    pose_matrix(s.pose, axes);
    for (int e = 0; e < 2; ++e) {
        const XrVector3f& p = views[e].pose.position;
        const float from[3] = {p.x - axes[12], p.y - axes[13], p.z - axes[14]};
        for (int k = 0; k < 3; ++k) eyes[e][k] = from[0] * axes[k * 4] + from[1] * axes[k * 4 + 1] + from[2] * axes[k * 4 + 2];
    }
    const float scale = s.widthM / (s.high[0] - s.low[0]);
    why = "seen from behind or too close";
    if (!standing_window(eyes, scale, l, r, d, u)) return 0;
    why = "no swapchain image";

    // About a texel per pixel of the eye where the window is nearest: the compositor's filter makes the edges of a finer
    // picture crawl.
    float perMetre = (std::min)(kStandW / (r - l), kStandH / (u - d));
    const float across = tanf(views[0].fov.angleRight) - tanf(views[0].fov.angleLeft);
    for (int e = 0; f.eyeWidth && across > 0.0f && e < 2; ++e) {
        const float x = eyes[e][0] - std::clamp(eyes[e][0], l, r), y = eyes[e][1] - std::clamp(eyes[e][1], d, u), z = eyes[e][2];
        const float want = 1.25f * f.eyeWidth / across / sqrtf(x * x + y * y + z * z);
        perMetre = (std::min)(perMetre, want);
    }
    const uint32_t w = (std::max)(1u, static_cast<uint32_t>((r - l) * perMetre)), h = (std::max)(1u, static_cast<uint32_t>((u - d) * perMetre));
    for (int e = 0; e < 2; ++e) {
        const float x = eyes[e][0], y = eyes[e][1], z = eyes[e][2];
        views[e].pose.orientation = s.pose.orientation;
        views[e].fov = {atanf((l - x) / z), atanf((r - x) / z), atanf((u - y) / z), atanf((d - y) / z)};
    }

    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    uint32_t index = 0;
    if (XR_FAILED(xrAcquireSwapchainImage(s.swapchain, &ai, &index))) return 0;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = XR_INFINITE_DURATION;
    const bool ready = XR_SUCCEEDED(xrWaitSwapchainImage(s.swapchain, &wi)) && index < s.targets.size();
    if (ready) render_standing(f, views, scale, w, h, s.targets[index].texture);
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    if (XR_FAILED(xrReleaseSwapchainImage(s.swapchain, &ri)) || !ready) return 0;

    const float mid[2] = {(l + r) * 0.5f, (d + u) * 0.5f};
    for (int e = 0; e < 2; ++e) {
        XrCompositionLayerQuad& q = g_standLayers[e];
        q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
        q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        q.space = f.space;
        q.eyeVisibility = e ? XR_EYE_VISIBILITY_RIGHT : XR_EYE_VISIBILITY_LEFT;
        q.subImage.swapchain = s.swapchain;
        q.subImage.imageRect = {{static_cast<int32_t>(e * kStandW), 0}, {static_cast<int32_t>(w), static_cast<int32_t>(h)}};
        q.pose.orientation = s.pose.orientation;
        q.pose.position = {axes[12] + axes[0] * mid[0] + axes[4] * mid[1], axes[13] + axes[1] * mid[0] + axes[5] * mid[1],
                           axes[14] + axes[2] * mid[0] + axes[6] * mid[1]};
        q.size = {r - l, u - d};
        out[e] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&q);
    }
    why = "shown";
    return 2;
}

uint32_t draw_standing(const Frame& f, const XrCompositionLayerBaseHeader** out, uint32_t room) {
    static const char* s_last = "not asked for";
    const char* why = "not asked for";
    const uint32_t n = place_standing(f, out, room, why);
    if (why != s_last) BVR_LOG("xr: %ls: %s", g_stand.file.c_str(), why);
    s_last = why;
    return n;
}

void release() {
    free_standing();
    g_stand.missing = false;
    forget_models(); // ours have no handles
    g_builtin[0].reset(), g_builtin[1].reset();
    g_usingBuiltin = false;
    g_assets.clear();
    g_images.clear();
    if (g_swapchain != XR_NULL_HANDLE) xrDestroySwapchain(g_swapchain);
    g_swapchain = XR_NULL_HANDLE;
    rel(g_rtv), rel(g_dsv), rel(g_color), rel(g_depthTex), rel(g_vs), rel(g_ps), rel(g_standPs), rel(g_layout), rel(g_constants);
    rel(g_sampler), rel(g_raster), rel(g_depth);
    g_failed = false;
    g_stale = true;
    g_session = XR_NULL_HANDLE; // the preview's picture stays: it holds no session child, preview_release_if_idle frees it
}

void set_session(XrSession session) { g_session = session; }

PreviewTune& preview_tune() { return g_pvTune; }

ID3D11ShaderResourceView* preview(ID3D11Device* device, ID3D11DeviceContext* context, uint32_t tile,
                                  std::vector<Anchor>& anchors) {
    anchors.clear();
    if (g_session == XR_NULL_HANDLE || !device || !context || !tile) return nullptr;
    std::lock_guard<std::mutex> lock(g_pvMutex);
    g_pvUsedMs = GetTickCount64();
    const Frame f{g_session, XR_NULL_HANDLE, 0, device, context, g_format};
    refresh(f); // the models load here when no menu has shown them yet
    const Model* byHand[2] = {};
    for (const Model& m : g_models)
        if (m.hand >= 0 && m.hand < 2 && m.asset && m.asset->ok && !byHand[m.hand]) byHand[m.hand] = &m;
    if (!byHand[0] && !byHand[1]) {
        static size_t s_said = SIZE_MAX;
        if (s_said != g_models.size()) BVR_LOG("xr: controller preview: %u model(s), none placed on a hand", static_cast<unsigned>(g_models.size()));
        s_said = g_models.size();
        return nullptr;
    }
    if (!make_pipeline(device) || !preview_target(device, tile)) return nullptr;
    preview_render(context, byHand, anchors);
    return g_pvSrv;
}

void preview_release_if_idle(uint64_t idleMs) {
    std::lock_guard<std::mutex> lock(g_pvMutex);
    // ponytail: freed by time, not by a hand-off: a present that stalls longer than idleMs between the panel's draw and
    // its render would read a freed picture. A "panel closed" call from the overlay closes that if it ever shows.
    if (g_pvSrv && GetTickCount64() - g_pvUsedMs >= idleMs) preview_free();
}

} // namespace bvr::vr::controller_models

#endif // BVR_WITH_OPENXR
