// See afw_gpu.h.
#include "game/bioshock1r/afw_gpu.h"

#include <d3d11.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

// Built from afw_gpu.hlsl.
#include "afw_vsmesh.h"
#include "afw_psmesh.h"
#include "afw_vsfull.h"
#include "afw_pscompose.h"

namespace bvr::b1r::afw {
namespace {

template <class T> void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }
void put(char* why, size_t cap, const char* fmt, ...) {
    if (!why || !cap) return;
    va_list a; va_start(a, fmt);
    _vsnprintf_s(why, cap, _TRUNCATE, fmt, a);
    va_end(a);
}

struct alignas(16) CB {
    float srcLocSky[4], srcFwdTanH[4], srcRightTanV[4], srcUpGrid[4];
    float tgtLocFar[4], tgtFwdTanH[4], tgtRightTanV[4], tgtUpEdgeRel[4];
    float othLocStaleRel[4], othFwdTanH[4], othRightTanV[4], othUpStaleAbs[4];
    float dims[4], othDims[4], compose[4], outDims[4];
    float fg[4];   // hand depth gain, band (uu)
    float maskFlags[4], refineFlags[4];
    float fgSrcLoc[4], fgSrcFwd[4], fgSrcRight[4], fgSrcUp[4];
    float handFromW[2][4], handTo[2][4], handM[6][4];
    float beforeLoc[4], beforeFwdTanH[4], beforeRightTanV[4], beforeUp[4];
};
static_assert(sizeof(CB) == 37 * 16, "CB layout");

void set4(float* d, const float* s, float w) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = w; }

void set_hands(CB& cb, const Source& s, const Params& p) {
    if (!p.refine || s.handZeroUu <= 0.0f) return;   // the mesh-only control stays as it was
    for (int h = 0; h < 2; ++h) {
        const auto& m = s.hand[h];
        set4(cb.handFromW[h], m.cur, m.valid ? m.weight : 0.0f);
        set4(cb.handTo[h], m.prev, h ? s.handZeroUu : s.handFullUu);
        for (int r = 0; r < 3; ++r) set4(cb.handM[h * 3 + r], m.m + r * 3, 0.0f);
    }
}

const float kFarUu = 400000.0f;   // z-buffer encoding range (the sky sits at skyUu < this)

// Every piece of pipeline state these passes set, saved and put back.
struct SavedState {
    ID3D11DeviceContext* ctx;
    // All eight OM slots: fetching and re-binding only two would silently unbind
    // render targets 2..7 of whatever the game had bound at Present.
    ID3D11RenderTargetView* rtv[8] = {};
    ID3D11DepthStencilView* dsv = nullptr;
    ID3D11BlendState* blend = nullptr; FLOAT bf[4] = {}; UINT mask = 0;
    ID3D11DepthStencilState* ds = nullptr; UINT sref = 0;
    ID3D11RasterizerState* rs = nullptr;
    D3D11_VIEWPORT vp[1] = {}; UINT nvp = 1;
    ID3D11VertexShader* vs = nullptr; ID3D11PixelShader* ps = nullptr;
    ID3D11GeometryShader* gs = nullptr; ID3D11HullShader* hs = nullptr; ID3D11DomainShader* dsh = nullptr;
    ID3D11Buffer* vcb = nullptr; ID3D11Buffer* pcb = nullptr;
    ID3D11ShaderResourceView* vsrv[4] = {}; ID3D11ShaderResourceView* psrv[15] = {};
    ID3D11SamplerState* vsmp[2] = {}; ID3D11SamplerState* psmp[2] = {};
    ID3D11InputLayout* il = nullptr; D3D11_PRIMITIVE_TOPOLOGY topo{};
    explicit SavedState(ID3D11DeviceContext* c) : ctx(c) {
        ctx->OMGetRenderTargets(8, rtv, &dsv);
        ctx->OMGetBlendState(&blend, bf, &mask);
        ctx->OMGetDepthStencilState(&ds, &sref);
        ctx->RSGetState(&rs);
        ctx->RSGetViewports(&nvp, vp);
        ctx->VSGetShader(&vs, nullptr, nullptr); ctx->PSGetShader(&ps, nullptr, nullptr);
        ctx->GSGetShader(&gs, nullptr, nullptr); ctx->HSGetShader(&hs, nullptr, nullptr); ctx->DSGetShader(&dsh, nullptr, nullptr);
        ctx->VSGetConstantBuffers(0, 1, &vcb); ctx->PSGetConstantBuffers(0, 1, &pcb);
        ctx->VSGetShaderResources(0, 4, vsrv); ctx->PSGetShaderResources(0, 15, psrv);
        ctx->VSGetSamplers(0, 2, vsmp); ctx->PSGetSamplers(0, 2, psmp);
        ctx->IAGetInputLayout(&il); ctx->IAGetPrimitiveTopology(&topo);
    }
    ~SavedState() {
        ID3D11ShaderResourceView* none[15] = {};
        ctx->VSSetShaderResources(0, 4, none); ctx->PSSetShaderResources(0, 15, none);
        ctx->OMSetRenderTargets(8, rtv, dsv);
        ctx->OMSetBlendState(blend, bf, mask);
        ctx->OMSetDepthStencilState(ds, sref);
        ctx->RSSetState(rs);
        if (nvp) ctx->RSSetViewports(nvp, vp);
        ctx->VSSetShader(vs, nullptr, 0); ctx->PSSetShader(ps, nullptr, 0);
        ctx->GSSetShader(gs, nullptr, 0); ctx->HSSetShader(hs, nullptr, 0); ctx->DSSetShader(dsh, nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, &vcb); ctx->PSSetConstantBuffers(0, 1, &pcb);
        ctx->VSSetShaderResources(0, 4, vsrv); ctx->PSSetShaderResources(0, 15, psrv);
        ctx->VSSetSamplers(0, 2, vsmp); ctx->PSSetSamplers(0, 2, psmp);
        ctx->IASetInputLayout(il); ctx->IASetPrimitiveTopology(topo);
        for (auto*& r : rtv) rel(r);
        rel(dsv); rel(blend); rel(ds); rel(rs); rel(vs); rel(ps); rel(gs); rel(hs); rel(dsh);
        rel(vcb); rel(pcb); rel(il);
        for (auto*& s : vsrv) rel(s);
        for (auto*& s : psrv) rel(s);
        for (auto*& s : vsmp) rel(s);
        for (auto*& s : psmp) rel(s);
    }
};

} // namespace

bool WarpGpu::init(ID3D11Device* dev, char* why, size_t cap) {
    if (ready_) return true;
    bool ok = SUCCEEDED(dev->CreateVertexShader(g_vsmesh, sizeof(g_vsmesh), nullptr, &vsMesh_)) &&
              SUCCEEDED(dev->CreatePixelShader(g_psmesh, sizeof(g_psmesh), nullptr, &psMesh_)) &&
              SUCCEEDED(dev->CreateVertexShader(g_vsfull, sizeof(g_vsfull), nullptr, &vsFull_)) &&
              SUCCEEDED(dev->CreatePixelShader(g_pscompose, sizeof(g_pscompose), nullptr, &psCompose_));
    if (!ok) { put(why, cap, "shaders"); shutdown(); return false; }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(CB); bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    D3D11_SAMPLER_DESC sl = {};
    sl.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sl.AddressU = sl.AddressV = sl.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sl.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_SAMPLER_DESC sp = sl;
    sp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
    D3D11_BLEND_DESC bl = {};
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    bl.RenderTarget[1].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    bl.IndependentBlendEnable = FALSE;
    D3D11_DEPTH_STENCIL_DESC dt = {};
    dt.DepthEnable = TRUE; dt.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dt.DepthFunc = D3D11_COMPARISON_LESS;
    D3D11_DEPTH_STENCIL_DESC dn = {};
    ok = SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &cb_)) &&
         SUCCEEDED(dev->CreateSamplerState(&sl, &linear_)) &&
         SUCCEEDED(dev->CreateSamplerState(&sp, &point_)) &&
         SUCCEEDED(dev->CreateRasterizerState(&rd, &raster_)) &&
         SUCCEEDED(dev->CreateBlendState(&bl, &blend_)) &&
         SUCCEEDED(dev->CreateDepthStencilState(&dt, &dsTest_)) &&
         SUCCEEDED(dev->CreateDepthStencilState(&dn, &dsOff_));
    if (!ok) { put(why, cap, "pipeline state"); shutdown(); return false; }
    ready_ = true;
    return true;
}

void WarpGpu::release_targets() {
    for (int i = 0; i < 2; ++i) {
        rel(colRtv_[i]); rel(colSrv_[i]); rel(col_[i]);
        rel(lzRtv_[i]); rel(lzSrv_[i]); rel(lz_[i]);
    }
    rel(zbDsv_); rel(zb_);
    rel(outRtv_); rel(out_);
    rel(handsRtv_); rel(hands_);
    w_ = h_ = seedW_ = seedH_ = 0;
    refine_ = hdr_ = false;
}

void WarpGpu::shutdown() {
    release_targets();
    rel(vsMesh_); rel(psMesh_); rel(vsFull_); rel(psCompose_);
    rel(cb_); rel(linear_); rel(point_); rel(raster_); rel(blend_); rel(dsTest_); rel(dsOff_);
    ready_ = false;
}

bool WarpGpu::ensure(ID3D11Device* dev, uint32_t w, uint32_t h, bool refine, bool hdr, char* why, size_t cap) {
    if (w == w_ && h == h_ && refine == refine_ && hdr == hdr_ && out_) return true;
    release_targets();
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = refine ? (w+1)/2 : w; d.Height = refine ? (h+1)/2 : h; d.MipLevels = 1; d.ArraySize = 1;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
    bool ok = true;
    for (int i = 0; ok && i < 2; ++i) {
        d.Format = refine ? DXGI_FORMAT_R32G32_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
        d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ok = SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &col_[i])) &&
             SUCCEEDED(dev->CreateRenderTargetView(col_[i], nullptr, &colRtv_[i])) &&
             SUCCEEDED(dev->CreateShaderResourceView(col_[i], nullptr, &colSrv_[i]));
        d.Format = DXGI_FORMAT_R32G32_FLOAT;   // x: signed depth, y: the hands
        ok = ok && SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &lz_[i])) &&
             SUCCEEDED(dev->CreateRenderTargetView(lz_[i], nullptr, &lzRtv_[i])) &&
             SUCCEEDED(dev->CreateShaderResourceView(lz_[i], nullptr, &lzSrv_[i]));
    }
    d.Format = DXGI_FORMAT_D32_FLOAT;
    d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ok = ok && SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &zb_)) &&
         SUCCEEDED(dev->CreateDepthStencilView(zb_, nullptr, &zbDsv_));
    const uint32_t sw=d.Width,sh=d.Height;
    d.Width=w;d.Height=h;
    d.Format = hdr ? DXGI_FORMAT_R11G11B10_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ok = ok && SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &out_)) &&
         SUCCEEDED(dev->CreateRenderTargetView(out_, nullptr, &outRtv_));
    if (!ok) { put(why, cap, "warp targets %ux%u", w, h); release_targets(); return false; }
    w_ = w; h_ = h; seedW_=sw;seedH_=sh;refine_=refine;hdr_=hdr;
    return true;
}

bool WarpGpu::mesh(ID3D11DeviceContext* ctx, const Source& src, const Source& other, const Params& p, int which,
                   bool staleTest) {
    const float zero4[4] = {0, 0, 0, 0};
    ctx->ClearRenderTargetView(colRtv_[which], zero4);
    ctx->ClearRenderTargetView(lzRtv_[which], zero4);
    ctx->ClearDepthStencilView(zbDsv_, D3D11_CLEAR_DEPTH, 1.0f, 0);
    if (!src.valid || !src.color || !src.depth || !src.depthW || !src.depthH) return false;
    const int g = p.grid < 1 ? 1 : p.grid > 16 ? 16 : p.grid;
    const uint32_t cx = (src.depthW - 1 + g - 1) / g, cy = (src.depthH - 1 + g - 1) / g;
    CB cb = {};
    set4(cb.srcLocSky, src.cam.loc, p.skyUu);
    set4(cb.srcFwdTanH, src.cam.fwd, src.cam.tanH);
    set4(cb.srcRightTanV, src.cam.right, src.cam.tanV);
    set4(cb.srcUpGrid, src.cam.up, (float)g);
    const auto& fgCam = src.foregroundCameraValid ? src.foregroundCam : src.cam;
    set4(cb.fgSrcLoc, fgCam.loc, src.foregroundCameraValid ? 1.0f : 0.0f); set4(cb.fgSrcFwd, fgCam.fwd, 0);
    set4(cb.fgSrcRight, fgCam.right, 0); set4(cb.fgSrcUp, fgCam.up, 0);
    set_hands(cb, src, p);
    set4(cb.tgtLocFar, p.target.loc, kFarUu);
    set4(cb.tgtFwdTanH, p.target.fwd, p.target.tanH);
    set4(cb.tgtRightTanV, p.target.right, p.target.tanV);
    set4(cb.tgtUpEdgeRel, p.target.up, p.edgeRel);
    set4(cb.othLocStaleRel, other.cam.loc, p.staleRel);
    set4(cb.othFwdTanH, other.cam.fwd, other.cam.tanH);
    set4(cb.othRightTanV, other.cam.right, other.cam.tanV);
    set4(cb.othUpStaleAbs, other.cam.up, p.staleAbsUu);
    cb.dims[0] = (float)src.depthW; cb.dims[1] = (float)src.depthH; cb.dims[2] = (float)cx; cb.dims[3] = (float)cy;
    cb.othDims[0] = (float)other.depthW; cb.othDims[1] = (float)other.depthH;
    cb.othDims[2] = (staleTest && other.valid && other.depth) ? 1.0f : 0.0f;
    cb.othDims[3] = p.edgeAbsUu;
    cb.outDims[0] = (float)p.w; cb.outDims[1] = (float)p.h; cb.outDims[2] = p.hdrWorld ? 1.0f : 0.0f;
    cb.fg[0] = p.fgGain > 0.05f ? p.fgGain : 1.0f; cb.fg[1] = p.fgGain != 1.0f ? p.fgBandUu : 0.0f;
    cb.fg[2] = 0.0f;
    cb.fg[3] = p.fgTanGain > 0.1f ? p.fgTanGain : 1.0f;
    const bool useMask = p.handsFromFresh && src.mask;
    const bool othMask = p.handsFromFresh && other.valid && other.mask;
    cb.maskFlags[0] = useMask ? (src.invertedMask ? 2.0f : 1.0f) : 0.0f;
    // A's hands are dropped only when B is there to supply them.
    cb.maskFlags[1] = useMask && which == 0 && other.valid && other.depth ? 1.0f : 0.0f;
    cb.maskFlags[2] = othMask ? (other.invertedMask ? 2.0f : 1.0f) : 0.0f;
    cb.maskFlags[3] = p.handsFromFresh ? 1.0f : 0.0f;
    cb.refineFlags[0] = p.refine ? 1.0f : 0.0f;
    D3D11_MAPPED_SUBRESOURCE m = {};
    if (FAILED(ctx->Map(cb_, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    memcpy(m.pData, &cb, sizeof(cb));
    ctx->Unmap(cb_, 0);
    ID3D11RenderTargetView* rtvs[2] = {colRtv_[which], lzRtv_[which]};
    ctx->OMSetRenderTargets(2, rtvs, zbDsv_);
    ctx->OMSetDepthStencilState(dsTest_, 0);
    ID3D11ShaderResourceView* vsrv[4] = {src.depth, nullptr, nullptr, useMask ? src.mask : nullptr};
    ID3D11ShaderResourceView* psrv[5] = {nullptr, src.color, other.depth, useMask ? src.mask : nullptr,
                                         othMask ? other.mask : nullptr};
    ID3D11SamplerState* smp[2] = {linear_, point_};
    ctx->VSSetShader(vsMesh_, nullptr, 0);
    ctx->PSSetShader(psMesh_, nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, &cb_);
    ctx->PSSetConstantBuffers(0, 1, &cb_);
    ctx->VSSetShaderResources(0, 4, vsrv);
    ctx->PSSetShaderResources(0, 5, psrv);
    ctx->PSSetSamplers(0, 2, smp);
    // In bands. SV_VertexID restarts at 0 in each draw (measured: afw-gpu-tests compares the
    // bands against one draw), so each band's first vertex rides in the constant buffer.
    const uint32_t total = cx * cy * 6;
    const uint32_t band = p.maxDrawVerts >= 6 ? p.maxDrawVerts / 6 * 6 : total;
    for (uint32_t start = 0; start < total; start += band) {
        if (start) {
            cb.fg[2] = (float)start;   // exact: total < 2^24
            if (FAILED(ctx->Map(cb_, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
            memcpy(m.pData, &cb, sizeof(cb));
            ctx->Unmap(cb_, 0);
        }
        ctx->Draw(total - start < band ? total - start : band, 0);
    }
    ID3D11ShaderResourceView* none[11] = {};
    ctx->VSSetShaderResources(0, 4, none);
    ctx->PSSetShaderResources(0, 11, none);
    return true;
}

bool WarpGpu::run(ID3D11Device* dev, ID3D11DeviceContext* ctx, const Source& held, const Source& fresh,
                  const Params& p, char* why, size_t cap) {
    if (!ready_ && !init(dev, why, cap)) return false;
    if (!p.w || !p.h) { put(why, cap, "no size"); return false; }
    if (!held.valid && !fresh.valid) { put(why, cap, "no source"); return false; }
    if (p.hdrWorld && (!p.refine || !p.nativeForeground || !p.foregroundTransmittance ||
        (held.valid && !held.mask) || (fresh.valid && !fresh.mask))) {
        put(why,cap,"HDR foreground inputs/refined world masks missing");return false;
    }
    if (!ensure(dev, p.w, p.h, p.refine, p.hdrWorld, why, cap)) return false;
    SavedState saved(ctx);
    D3D11_VIEWPORT vp = {0, 0, (float)seedW_, (float)seedH_, 0, 1};
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(raster_);
    ctx->OMSetBlendState(blend_, nullptr, 0xFFFFFFFF);
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->HSSetShader(nullptr, nullptr, 0);
    ctx->DSSetShader(nullptr, nullptr, 0);
    const bool haveA = p.useHeld && held.valid && mesh(ctx, held, fresh, p, 0, p.staleTest);
    if (!haveA && !p.useHeld) mesh(ctx, Source{}, fresh, p, 0, false);   // clears A
    const bool haveB = p.useFresh && fresh.valid && mesh(ctx, fresh, held, p, 1, false);
    if (!haveB && !p.useFresh) mesh(ctx, Source{}, held, p, 1, false);   // clears B
    // Compose into the native output; only the seed passes are half-sized.
    vp.Width=(float)p.w;vp.Height=(float)p.h;ctx->RSSetViewports(1,&vp);
    CB cb = {};
    set4(cb.srcLocSky,held.cam.loc,p.skyUu);
    set4(cb.srcFwdTanH,held.cam.fwd,held.cam.tanH);
    set4(cb.srcRightTanV,held.cam.right,held.cam.tanV);
    set4(cb.srcUpGrid,held.cam.up,(float)p.grid);
    const auto& fgCam = held.foregroundCameraValid ? held.foregroundCam : held.cam;
    set4(cb.fgSrcLoc,fgCam.loc,held.foregroundCameraValid?1.0f:0.0f);set4(cb.fgSrcFwd,fgCam.fwd,0);
    set4(cb.fgSrcRight,fgCam.right,0);set4(cb.fgSrcUp,fgCam.up,0);
    set_hands(cb,held,p);
    set4(cb.tgtLocFar,p.target.loc,kFarUu);
    set4(cb.tgtFwdTanH,p.target.fwd,p.target.tanH);
    set4(cb.tgtRightTanV,p.target.right,p.target.tanV);
    set4(cb.tgtUpEdgeRel,p.target.up,p.edgeRel);
    set4(cb.othLocStaleRel,fresh.cam.loc,p.staleRel);
    set4(cb.othFwdTanH,fresh.cam.fwd,fresh.cam.tanH);
    set4(cb.othRightTanV,fresh.cam.right,fresh.cam.tanV);
    set4(cb.othUpStaleAbs,fresh.cam.up,p.staleAbsUu);
    cb.dims[0]=(float)held.depthW;cb.dims[1]=(float)held.depthH;
    cb.dims[2]=(float)seedW_;cb.dims[3]=(float)seedH_;
    cb.othDims[0]=(float)fresh.depthW;cb.othDims[1]=(float)fresh.depthH;cb.othDims[3]=p.edgeAbsUu;
    cb.fg[0]=p.fgGain>0.05f?p.fgGain:1.0f;cb.fg[1]=p.fgGain!=1.0f?p.fgBandUu:0.0f;
    cb.fg[3]=p.fgTanGain>0.1f?p.fgTanGain:1.0f;
    cb.refineFlags[0]=p.refine?1.0f:0.0f;
    cb.refineFlags[1]=p.staleTest?1.0f:0.0f;
    cb.refineFlags[2]=p.handsFromFresh && held.mask?(held.invertedMask?2.0f:1.0f):0.0f;
    cb.refineFlags[3]=p.handsFromFresh && fresh.mask?(fresh.invertedMask?2.0f:1.0f):0.0f;
    cb.compose[0] = p.nearerRel; cb.compose[1] = p.tint ? 1.0f : 0.0f;
    cb.compose[2] = haveA ? 1.0f : 0.0f; cb.compose[3] = haveB ? 1.0f : 0.0f;
    cb.outDims[0] = (float)p.w; cb.outDims[1] = (float)p.h; cb.outDims[2] = p.hdrWorld ? 1.0f : 0.0f;
    cb.outDims[3] = p.stillHands ? 1.0f : 0.0f;
    cb.maskFlags[3] = p.handsFromFresh ? 1.0f : 0.0f;
    const Source& before = p.before;
    const bool compare = before.valid && before.color && before.depth && !p.hdrWorld;
    set4(cb.beforeLoc, before.cam.loc, compare ? 1.0f : 0.0f);
    set4(cb.beforeFwdTanH, before.cam.fwd, before.cam.tanH);
    set4(cb.beforeRightTanV, before.cam.right, before.cam.tanV);
    set4(cb.beforeUp, before.cam.up, 0);
    D3D11_MAPPED_SUBRESOURCE m = {};
    if (FAILED(ctx->Map(cb_, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { put(why, cap, "map"); return false; }
    memcpy(m.pData, &cb, sizeof(cb));
    ctx->Unmap(cb_, 0);
    if (p.handsImage && !hands_) {
        D3D11_TEXTURE2D_DESC d = {};
        out_->GetDesc(&d);
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (FAILED(dev->CreateTexture2D(&d, nullptr, &hands_)) ||
            FAILED(dev->CreateRenderTargetView(hands_, nullptr, &handsRtv_))) {
            rel(handsRtv_); rel(hands_);
        }
    }
    handsWritten_ = p.handsImage && hands_ && p.handsFromFresh && fresh.mask && (!haveA || held.mask);
    ID3D11RenderTargetView* targets[2] = {outRtv_, handsWritten_ ? handsRtv_ : nullptr};
    ctx->OMSetRenderTargets(2, targets, nullptr);
    ctx->OMSetDepthStencilState(dsOff_, 0);
    ID3D11ShaderResourceView* srv[15] = {colSrv_[0], lzSrv_[0], colSrv_[1], lzSrv_[1],
        held.valid && held.color ? held.color : fresh.color,held.depth,fresh.depth,held.color,fresh.color,
        p.handsFromFresh?held.mask:nullptr,p.handsFromFresh?fresh.mask:nullptr,
        p.nativeForeground,p.foregroundTransmittance,
        compare?before.color:nullptr,compare?before.depth:nullptr};
    ID3D11SamplerState* smp[2] = {linear_,point_};
    ctx->VSSetShader(vsFull_, nullptr, 0);
    ctx->PSSetShader(psCompose_, nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, &cb_);
    ctx->PSSetShaderResources(0, 15, srv);
    ctx->PSSetSamplers(0, 2, smp);
    ctx->Draw(3, 0);
    ++stats.runs;
    return true;
}

} // namespace bvr::b1r::afw
