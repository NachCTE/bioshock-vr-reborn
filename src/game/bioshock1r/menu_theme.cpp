// Approved Rapture artwork and native ImGui interaction, shared by the DLL and preview.
#include "menu_theme.h"
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#undef RGB
using Microsoft::WRL::ComPtr;
namespace bvr::b1r::menu::theme {
namespace {
static ImFont* g_title;
static ImFont* g_small;
static ImFont* g_body;
struct Art
{
    ComPtr<ID3D11ShaderResourceView> texture;
    float width=1, height=1;
    ImVec2 uv0{0,0}, uv1{1,1};
};
static Art g_art, g_banner, g_button, g_selected, g_pipe, g_water;
static float g_scale = 1;
static float g_text = 1;
static bool g_flat = false;
static ImVec4 RGB(int r, int g, int b, float a = 1)
{
    return ImVec4(r/255.f, g/255.f, b/255.f, a);
}
static const ImVec4 kIvory = RGB(236, 225, 197);
static const ImVec4 kMuted = RGB(166, 178, 166);
static const ImVec4 kBrass = RGB(191, 157, 94);
static const ImVec4 kDark = RGB(15, 28, 29);
// The flat look.
static const ImVec4 kWindow = RGB(13, 27, 30);
static const ImVec4 kBar = RGB(10, 21, 24);
static const ImVec4 kCard = RGB(19, 38, 41);
static const ImVec4 kSelected = RGB(43, 42, 28);
static const ImVec4 kLine = RGB(44, 66, 69);
static const ImVec4 kOff = RGB(43, 64, 68);
static const ImVec4 kKnob = RGB(20, 20, 12);
static constexpr float kFlatFont = 28; // about 1 degree on the 1600 px, 55 degree canvas
static float U(float n) { return n * g_scale; }
static ImVec2 Center()
{
    auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    return ImVec2((a.x+b.x)*.5f, (a.y+b.y)*.5f);
}
static void Theme()
{
    ImGui::StyleColorsDark();
    auto& s = ImGui::GetStyle();
    s.WindowPadding = ImVec2(30, 27);
    s.FramePadding = ImVec2(12, 8);
    s.ItemSpacing = ImVec2(10, 11);
    s.ItemInnerSpacing = ImVec2(9, 6);
    s.WindowRounding = s.FrameRounding = s.TabRounding = 0;
    s.WindowBorderSize = 0;
    s.FrameBorderSize = 1;
    s.ScrollbarSize = 14;
    s.GrabMinSize = 18;
    s.GrabRounding = 0;
    s.Colors[ImGuiCol_Text] = kIvory;
    s.Colors[ImGuiCol_TextDisabled] = kMuted;
    s.Colors[ImGuiCol_WindowBg] = kDark;
    s.Colors[ImGuiCol_ChildBg] = ImVec4(0,0,0,0);
    s.Colors[ImGuiCol_Border] = RGB(92, 106, 91);
    s.Colors[ImGuiCol_Button] = RGB(25, 45, 46);
    s.Colors[ImGuiCol_ButtonHovered] = RGB(43, 66, 62);
    s.Colors[ImGuiCol_ButtonActive] = RGB(63, 88, 79);
    s.Colors[ImGuiCol_FrameBg] = RGB(19, 37, 38);
    s.Colors[ImGuiCol_FrameBgHovered] = RGB(36, 61, 58);
    s.Colors[ImGuiCol_FrameBgActive] = RGB(46, 74, 67);
    s.Colors[ImGuiCol_SliderGrab] = kBrass;
    s.Colors[ImGuiCol_SliderGrabActive] = RGB(228, 197, 136);
    s.Colors[ImGuiCol_CheckMark] = kBrass;
    s.Colors[ImGuiCol_CheckboxSelectedBg] = RGB(25,45,46);
    s.Colors[ImGuiCol_NavCursor] = RGB(235, 206, 151);
    s.Colors[ImGuiCol_ScrollbarGrab] = RGB(114, 105, 77);
    s.Colors[ImGuiCol_ScrollbarBg] = RGB(12, 22, 23);
    s.Colors[ImGuiCol_Header] = RGB(181, 165, 127);
    s.Colors[ImGuiCol_HeaderHovered] = RGB(194, 173, 129);
    s.Colors[ImGuiCol_HeaderActive] = RGB(213, 188, 138);
    s.Colors[ImGuiCol_Separator] = RGB(103, 90, 63);
    s.Colors[ImGuiCol_Tab] = RGB(17, 34, 35);
    s.Colors[ImGuiCol_TabHovered] = RGB(69, 71, 52);
    s.Colors[ImGuiCol_TabSelected] = RGB(76, 70, 49);
    s.Colors[ImGuiCol_TabSelectedOverline] = kBrass;
    s.ScaleAllSizes(g_scale);
    s.FontScaleMain = g_scale * g_text;
}
// The art is BC7 with one mip, already cropped to its visible part, so nothing is
// decoded and the whole texture is drawn.
static void LoadArt(ID3D11Device* device, int resourceId, Art& out)
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&LoadArt), &module);
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(resourceId), MAKEINTRESOURCEW(10));
    if (!resource) return;
    constexpr DWORD kHeader = 148; // magic + DDS_HEADER + DDS_HEADER_DXT10
    const auto bytes = SizeofResource(module, resource);
    const auto data = static_cast<const BYTE*>(LockResource(LoadResource(module,resource)));
    if (!data || bytes <= kHeader) return;
    DWORD head[kHeader / 4];
    memcpy(head, data, kHeader); // head[0] "DDS ", head[21] "DX10"
    const UINT h = head[3], w = head[4];
    if (head[0] != 0x20534444 || head[21] != 0x30315844 ||
        head[32] != DXGI_FORMAT_BC7_UNORM || !w || !h || w>4096 || h>4096 || w%4 || h%4 ||
        bytes != kHeader + w*h) return;
    D3D11_TEXTURE2D_DESC d{};
    d.Width=w; d.Height=h; d.MipLevels=1; d.ArraySize=1;
    d.Format=DXGI_FORMAT_BC7_UNORM; d.SampleDesc.Count=1;
    d.Usage=D3D11_USAGE_IMMUTABLE; d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial{data+kHeader,w*4,0}; // 16 bytes per 4x4 block
    ComPtr<ID3D11Texture2D> t;
    if (FAILED(device->CreateTexture2D(&d,&initial,&t)) ||
        FAILED(device->CreateShaderResourceView(t.Get(),nullptr,&out.texture))) return;
    out.width=(float)w; out.height=(float)h;
}
static void Material(const Art& art, ImVec2 a, ImVec2 b, ImU32 tint=IM_COL32_WHITE, float capRatio=.17f)
{
    tint=ImGui::GetColorU32(tint);
    auto* dl=ImGui::GetWindowDrawList();
    if(!art.texture){dl->AddRectFilled(a,b,ImGui::GetColorU32(kBrass));return;}
    const float cap=std::min((b.x-a.x)*.32f,(b.y-a.y)*art.width*capRatio/art.height);
    const float u1=art.uv0.x+(art.uv1.x-art.uv0.x)*capRatio;
    const float u2=art.uv1.x-(art.uv1.x-art.uv0.x)*capRatio;
    ImTextureID id=(ImTextureID)(uintptr_t)art.texture.Get();
    dl->AddImage(id,a,ImVec2(a.x+cap,b.y),art.uv0,ImVec2(u1,art.uv1.y),tint);
    dl->AddImage(id,ImVec2(a.x+cap,a.y),ImVec2(b.x-cap,b.y),ImVec2(u1,art.uv0.y),ImVec2(u2,art.uv1.y),tint);
    dl->AddImage(id,ImVec2(b.x-cap,a.y),b,ImVec2(u2,art.uv0.y),art.uv1,tint);
}
// Native ImGui owns hitboxes, focus, navigation and IDs; art only changes drawing.
struct Skin
{
    ImDrawList* dl=ImGui::GetWindowDrawList();
    ImDrawListSplitter split;
    Skin(){split.Split(dl,2);split.SetCurrentChannel(dl,1);}
    void Finish(const Art& art,ImVec2 a,ImVec2 b,ImU32 tint=IM_COL32_WHITE)
    {
        split.SetCurrentChannel(dl,0);Material(art,a,b,tint);split.Merge(dl);
    }
};
static bool PaintedButton(const char* label, ImVec2 size, bool selected=false)
{
    Skin skin;
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0,0,0,0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(1,1,1,.10f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(1,1,1,.16f));
    ImGui::PushStyleColor(ImGuiCol_Text,selected?kDark:kIvory);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
    bool changed=ImGui::Button(label,size);
    skin.Finish(selected?g_selected:g_button,ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
    ImGui::PopStyleVar();ImGui::PopStyleColor(4);
    return changed;
}
static bool PaintedSlider(const char* id,float* value,float min,float max,const char* format)
{
    Skin skin;
    ImVec2 start=ImGui::GetCursorScreenPos();
    const float width=ImGui::CalcItemWidth();
    char text[100];
    // A shared value column keeps every rail's right edge aligned, regardless
    // of its units or the number of digits in the current value.
    const float readout=U(90)*g_text;
    const float pipeWidth=std::max(U(60),width-readout);
    const float pipeHeight=std::max(U(39),ImGui::GetFontSize()+U(8));
    const float cap=std::min(pipeWidth*.2f,pipeHeight*g_pipe.width*.13f/g_pipe.height);
    ImGui::SetCursorScreenPos(ImVec2(start.x+cap,start.y));
    ImGui::SetNextItemWidth(pipeWidth-cap*2);
    ImGui::PushStyleColor(ImGuiCol_FrameBg,ImVec4(0,0,0,0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,ImVec4(0,0,0,0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive,ImVec4(0,0,0,0));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab,ImVec4(0,0,0,0));
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,ImVec4(0,0,0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(U(12),(pipeHeight-ImGui::GetFontSize())*.5f));
    // Preserve Ctrl+click exact input and keyboard navigation. The regular
    // centered slider number is hidden because the pipe has an inline readout.
    const bool typing=ImGui::TempInputIsActive(ImGui::GetID(id));
    ImGui::PushStyleColor(ImGuiCol_Text,typing?kIvory:ImVec4(0,0,0,0));
    bool changed=ImGui::SliderFloat(id,value,min,max,format,ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopStyleColor();
    auto* dl=skin.dl;
    skin.split.SetCurrentChannel(dl,0);
    ImVec2 a(start.x,start.y),b(start.x+pipeWidth,start.y+pipeHeight);
    float left=a.x+cap*.94f,right=b.x-cap*.94f;
    float top=a.y+pipeHeight*.20f,bottom=b.y-pipeHeight*.20f;
    float fill=left+(right-left)*std::clamp((*value-min)/(max-min),0.f,1.f);
    dl->AddRectFilled(ImVec2(left,top),ImVec2(right,bottom),IM_COL32(8,25,29,255));
    if(fill>left)dl->AddRectFilledMultiColor(ImVec2(left,top),ImVec2(fill,bottom),
        IM_COL32(65,160,173,255),IM_COL32(65,160,173,255),IM_COL32(17,72,93,255),IM_COL32(17,72,93,255));
    if(g_water.texture)
    {
        const float tile=(bottom-top)*g_water.width/g_water.height;
        for(float x=left;x<fill;x+=tile)
        {
            float edge=std::min(x+tile,fill);
            dl->AddImage((ImTextureID)(uintptr_t)g_water.texture.Get(),ImVec2(x,top),ImVec2(edge,bottom),ImVec2(0,0),ImVec2((edge-x)/tile,1),ImGui::GetColorU32(IM_COL32_WHITE));
        }
    }
    Material(g_pipe,a,b,IM_COL32_WHITE,.13f);
    if(fill>left){dl->AddLine(ImVec2(fill,top),ImVec2(fill,bottom),IM_COL32(182,236,232,255),U(2));}
    // Disabled controls fade as a whole, including their image-based artwork.
    // Native widgets above already inherit ImGui's disabled interaction state.
    sprintf_s(text,format,*value);
    dl->AddText(ImVec2(start.x+width-ImGui::CalcTextSize(text).x,
        start.y+(pipeHeight-ImGui::GetFontSize())*.5f),ImGui::GetColorU32(kIvory),text);
    skin.split.Merge(dl);
    ImGui::PopStyleVar(2);ImGui::PopStyleColor(5);
    return changed;
}
static void FrameArt(float w, float h)
{
    auto* d=ImGui::GetWindowDrawList();
    const auto origin=ImGui::GetWindowPos();
    const int first=d->VtxBuffer.Size;
    if (g_art.texture) d->AddImage((ImTextureID)(uintptr_t)g_art.texture.Get(),ImVec2(0,0),ImVec2(w,h));
    d->AddRectFilledMultiColor(ImVec2(U(22),U(210)),ImVec2(w-U(22),h-U(22)),
        IM_COL32(5,15,16,0),IM_COL32(5,15,16,0),IM_COL32(5,15,16,100),IM_COL32(5,15,16,100));
    auto gold=ImGui::GetColorU32(RGB(157,129,75,.8f));
    auto dim=ImGui::GetColorU32(RGB(113,98,67,.65f));
    d->AddRect(ImVec2(U(9),U(9)),ImVec2(w-U(9),h-U(9)),dim,0,0,U(1));
    d->AddRect(ImVec2(U(15),U(15)),ImVec2(w-U(15),h-U(15)),dim,0,0,U(1));
    for (int side=0;side<4;++side)
    {
        float x=side%2 ? w : 0, y=side/2 ? h : 0;
        float sx=side%2 ? -1.f : 1.f, sy=side/2 ? -1.f : 1.f;
        for (int i=0;i<3;++i)
        {
            float off=U(21.f+i*5.f), len=U(44.f-i*10.f);
            d->AddLine(ImVec2(x+sx*off,y+sy*(off+len)),ImVec2(x+sx*off,y+sy*off),gold,U(1));
            d->AddLine(ImVec2(x+sx*off,y+sy*off),ImVec2(x+sx*(off+len),y+sy*off),gold,U(1));
        }
    }
    for(int i=first;i<d->VtxBuffer.Size;++i) {
        d->VtxBuffer[i].pos.x += origin.x;
        d->VtxBuffer[i].pos.y += origin.y;
    }
}
static void Rule()
{
    auto p=ImGui::GetCursorScreenPos();
    float w=ImGui::GetContentRegionAvail().x, mid=p.x+w*.5f;
    auto* d=ImGui::GetWindowDrawList();
    auto c=ImGui::GetColorU32(kBrass);
    d->AddLine(ImVec2(p.x,p.y+U(5)),ImVec2(mid-U(24),p.y+U(5)),c,U(1));
    d->AddLine(ImVec2(mid+U(24),p.y+U(5)),ImVec2(p.x+w,p.y+U(5)),c,U(1));
    for(int i=-2;i<=2;++i)
    {
        float height=U(8.f-abs(i)*2.f);
        d->AddRectFilled(ImVec2(mid+U(i*5.f)-U(1),p.y+U(5)-height),
            ImVec2(mid+U(i*5.f)+U(1),p.y+U(8)),c);
    }
    ImGui::Dummy(ImVec2(w,U(13)));
}
static void Small(const char* text)
{
    ImGui::PushFont(g_small,14);
    ImGui::PushStyleColor(ImGuiCol_Text,kMuted);
    ImGui::TextWrapped("%s",text);
    ImGui::PopStyleColor(); ImGui::PopFont();
}
static bool Section(const char* label, bool open)
{
    Skin skin;
    ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0,0,0,0));
    ImGui::PushStyleColor(ImGuiCol_Header,ImVec4(0,0,0,0));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered,ImVec4(1,1,1,.1f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive,ImVec4(1,1,1,.16f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(U(14),U(11)));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
    bool result=ImGui::CollapsingHeader(label,open?ImGuiTreeNodeFlags_DefaultOpen:0);
    auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
    skin.Finish(g_banner,a,b);
    auto* dl=ImGui::GetWindowDrawList();
    float center=a.y+(b.y-a.y)*.5f;
    const ImU32 ink=ImGui::GetColorU32(kDark);
    float fontSize=ImGui::GetFontSize();
    float available=b.x-a.x-U(144);
    float measured=ImGui::CalcTextSize(label).x;
    if(measured>available) fontSize*=available/measured;
    dl->AddText(ImGui::GetFont(),fontSize,ImVec2(a.x+U(72),center-fontSize*.5f),ink,label);
    float x=a.x+U(57),r=U(5);
    if(result)dl->AddTriangleFilled(ImVec2(x-r,center-r*.5f),ImVec2(x+r,center-r*.5f),ImVec2(x,center+r),ink);
    else dl->AddTriangleFilled(ImVec2(x-r*.5f,center-r),ImVec2(x-r*.5f,center+r),ImVec2(x+r,center),ink);
    ImGui::PopStyleVar(2);ImGui::PopStyleColor(4);
    return result;
}

static void FlatTheme()
{
    ImGui::StyleColorsDark();
    auto& s = ImGui::GetStyle();
    const float round = .7f*kFlatFont;
    s.WindowPadding = ImVec2(18, 14);
    s.FramePadding = ImVec2(14, 11);
    s.ItemSpacing = ImVec2(10, 9);
    s.ItemInnerSpacing = ImVec2(8, 6);
    s.CellPadding = ImVec2(5, 4);
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = round;
    s.WindowBorderSize = s.ChildBorderSize = s.PopupBorderSize = s.FrameBorderSize = 2;
    s.ScrollbarSize = 18;
    s.ScrollbarRounding = round;
    s.GrabMinSize = 6;
    s.Colors[ImGuiCol_Text] = kIvory;
    s.Colors[ImGuiCol_TextDisabled] = kMuted;
    s.Colors[ImGuiCol_WindowBg] = kWindow;
    s.Colors[ImGuiCol_ChildBg] = ImVec4(0,0,0,0);
    s.Colors[ImGuiCol_PopupBg] = kCard;
    s.Colors[ImGuiCol_Border] = kLine;
    s.Colors[ImGuiCol_Button] = kCard;
    s.Colors[ImGuiCol_ButtonHovered] = kLine;
    s.Colors[ImGuiCol_ButtonActive] = kOff;
    s.Colors[ImGuiCol_FrameBg] = kWindow;
    s.Colors[ImGuiCol_FrameBgHovered] = kSelected;
    s.Colors[ImGuiCol_FrameBgActive] = kSelected;
    s.Colors[ImGuiCol_SliderGrab] = kBrass;
    s.Colors[ImGuiCol_SliderGrabActive] = kIvory;
    s.Colors[ImGuiCol_CheckMark] = kBrass;
    s.Colors[ImGuiCol_NavCursor] = kBrass;
    s.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0,0,0,0);
    s.Colors[ImGuiCol_ScrollbarGrab] = kOff;
    s.Colors[ImGuiCol_ScrollbarGrabHovered] = kLine;
    s.Colors[ImGuiCol_ScrollbarGrabActive] = kBrass;
    s.Colors[ImGuiCol_Header] = kSelected;
    s.Colors[ImGuiCol_HeaderHovered] = kLine;
    s.Colors[ImGuiCol_HeaderActive] = kOff;
    s.Colors[ImGuiCol_Separator] = kLine;
    s.ScaleAllSizes(g_scale);
    s.FontScaleMain = g_scale * g_text;
}
// A card or diagnostics heading: a plain collapsing header in the accent colour.
static bool Heading(const char* label, bool open)
{
    std::string caps(label);
    for (auto& c : caps) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    caps += "###";
    caps += label;
    ImGui::PushStyleColor(ImGuiCol_Text, kBrass);
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0,0,0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
    ImGui::PushFont(g_small, kFlatFont*.82f);
    const bool result = ImGui::CollapsingHeader(caps.c_str(), open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    return result;
}
// About 2 degrees on the canvas, for the trigger.
static float StepperHeight() { return std::max(ImGui::GetFrameHeight(), U(56)); }
static float SteppedValue(float value,int direction,float min,float max,const char* format)
{
    const char* point=strchr(format,'.');
    float scale=1; // of the last digit shown; rounding by it lands on the nearest float
    for(int i=point?atoi(point+1):0;i>0;--i) scale*=10;
    const float unit=1/scale;
    // A hundredth of the range, at most 1 and at least what is shown; whole degrees and counts over wide ranges.
    float step=std::max(unit,std::round(std::min(1.f,(max-min)/100.f)*scale)/scale);
    if((strstr(format,"deg") && max-min>=10) || (scale==1 && max-min>=4)) step=1;
    return std::clamp(std::round((value+direction*step)*scale)/scale,min,max);
}
static bool FlatSlider(const char* id,float* value,float min,float max,const char* format,int* step)
{
    const ImVec2 start=ImGui::GetCursorScreenPos();
    const float width=ImGui::CalcItemWidth(), height=step?StepperHeight():ImGui::GetFrameHeight(), gap=U(6);
    char low[64],high[64],text[64];
    sprintf_s(low,format,min);sprintf_s(high,format,max);
    // The value is set a little smaller. One width for most values, so the rails of a card end on one line.
    const float valueSize=ImGui::GetStyle().FontSizeBase*.85f;
    ImGui::PushFont(nullptr,valueSize);
    const float readout=std::max({ImGui::GetFontSize()*3.6f,ImGui::CalcTextSize(low).x,ImGui::CalcTextSize(high).x});
    ImGui::PopFont();
    const float button=step?height:0.f;
    const float track=std::max(U(40),width-readout-gap*(step?3.f:1.f)-button*2);
    const float left=start.x+(step?button+gap:0.f);
    bool changed=false;
    if(step) {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(0,0));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,U(14));
        for(int side=0;side<2;++side) {
            ImGui::SetCursorScreenPos(ImVec2(side?left+track+gap:start.x,start.y));
            if(ImGui::Button(side?"+##more":"-##less",ImVec2(button,button))) {
                *step=side?1:-1;
                *value=SteppedValue(*value,*step,min,max,format);
                changed=true;
            }
        }
        ImGui::PopStyleVar(2);
    }
    ImGui::SetCursorScreenPos(ImVec2(left,start.y));
    ImGui::SetNextItemWidth(track);
    // Keep Ctrl+click exact input and keyboard navigation; only the drawing is ours.
    const bool typing=ImGui::TempInputIsActive(ImGui::GetID(id));
    if(!typing) {
        auto* dl=ImGui::GetWindowDrawList();
        const float rail=ImGui::GetFontSize()*.45f, top=start.y+(height-rail)*.5f;
        const float fill=track*std::clamp((*value-min)/(max-min),0.f,1.f);
        dl->AddRectFilled(ImVec2(left,top),ImVec2(left+track,top+rail),ImGui::GetColorU32(kOff),rail*.5f);
        if(fill>0) dl->AddRectFilled(ImVec2(left,top),ImVec2(left+fill,top+rail),ImGui::GetColorU32(kBrass),rail*.5f);
        sprintf_s(text,format,*value);
        ImGui::PushFont(nullptr,valueSize);
        dl->AddText(ImVec2(start.x+width-ImGui::CalcTextSize(text).x,start.y+(height-ImGui::GetFontSize())*.5f),
            ImGui::GetColorU32(kMuted),text);
        ImGui::PopFont();
        const ImVec4 none(0,0,0,0);
        for(int col:{ImGuiCol_Text,ImGuiCol_FrameBg,ImGuiCol_FrameBgHovered,ImGuiCol_FrameBgActive,
                     ImGuiCol_SliderGrab,ImGuiCol_SliderGrabActive}) ImGui::PushStyleColor(col,none);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
    }
    // The value is only drawn: tell the window it is there, or a popup sizes itself without it.
    auto& used=ImGui::GetCurrentWindow()->DC.CursorMaxPos.x;
    used=std::max(used,start.x+width);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
        ImVec2(ImGui::GetStyle().FramePadding.x,(height-ImGui::GetFontSize())*.5f));
    changed|=ImGui::SliderFloat(id,value,min,max,format,ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopStyleVar();
    if(!typing) {ImGui::PopStyleVar();ImGui::PopStyleColor(6);}
    return changed;
}
static ImGuiStyle g_savedStyle;
static float g_savedGlobalScale;
static ID3D11Device* g_device = nullptr; // kept so the art can come back after release_art()
static bool g_artReleased = false; // begin() loads it again once, not every frame when a file fails
static void LoadAllArt() {
    if(g_flat) return;
    LoadArt(g_device,301,g_art);LoadArt(g_device,302,g_banner);
    LoadArt(g_device,303,g_button);LoadArt(g_device,304,g_selected);
    LoadArt(g_device,305,g_pipe);LoadArt(g_device,306,g_water);
}
} // namespace
void set_flat(bool flat) {g_flat=flat;}
void initialize(ID3D11Device* device) {
    // The standalone launcher can render several independent ImGui contexts.
    // A missing optional font must fall back to this context, never the last.
    g_body=g_title=g_small=nullptr;
    auto& io=ImGui::GetIO();
    char windows[MAX_PATH]{};
    GetWindowsDirectoryA(windows,MAX_PATH);
    char font[MAX_PATH]{};
    if(g_flat) {
        sprintf_s(font,"%s/Fonts/segoeui.ttf",windows);
        if(GetFileAttributesA(font)!=INVALID_FILE_ATTRIBUTES) g_body=io.Fonts->AddFontFromFileTTF(font,kFlatFont);
        if(!g_body) g_body=io.Fonts->AddFontDefault();
        g_title=g_small=g_body;
        g_device=device;
        return;
    }
    sprintf_s(font,"%s/Fonts/georgia.ttf",windows);
    if(GetFileAttributesA(font)!=INVALID_FILE_ATTRIBUTES) g_body=io.Fonts->AddFontFromFileTTF(font,19);
    if(!g_body) g_body=io.Fonts->AddFontDefault();
    sprintf_s(font,"%s/Fonts/PERTILI.TTF",windows);
    if(GetFileAttributesA(font)!=INVALID_FILE_ATTRIBUTES) g_title=io.Fonts->AddFontFromFileTTF(font,48);
    if(!g_title) g_title=g_body;
    sprintf_s(font,"%s/Fonts/segoeui.ttf",windows);
    if(GetFileAttributesA(font)!=INVALID_FILE_ATTRIBUTES) g_small=io.Fonts->AddFontFromFileTTF(font,14);
    if(!g_small) g_small=g_body;
    g_device=device;
    LoadAllArt();
}
void begin(float scale,float textScale) {
    if(g_artReleased && g_device) {g_artReleased=false;LoadAllArt();} // released while the panel was closed
    g_savedStyle=ImGui::GetStyle();
    g_savedGlobalScale=ImGui::GetIO().FontGlobalScale;
    ImGui::GetIO().FontGlobalScale=1;
    g_scale=scale;g_text=textScale;
    if(g_flat) FlatTheme(); else Theme();
    ImGui::PushFont(g_body,g_flat?kFlatFont:19);
}
void end() {
    ImGui::PopFont();
    ImGui::GetStyle()=g_savedStyle;
    ImGui::GetIO().FontGlobalScale=g_savedGlobalScale;
}
void background(){auto s=ImGui::GetWindowSize();FrameArt(s.x,s.y);}
void title(){
    const float size=std::min(U(48),(ImGui::GetWindowSize().x-U(90))/7.8f);
    ImGui::PushFont(g_title,size/(g_scale*g_text));
    ImGui::TextUnformatted("BIOSHOCK VR");ImGui::PopFont();
}
void subtitle(){
    ImGui::PushFont(g_small,14);
    ImGui::TextColored(kBrass,"R A P T U R E   /   V R   S E T T I N G S");
    ImGui::PopFont();
}
void rule(){Rule();}
void note(const char* text){
    if(!g_flat) {Small(text);return;}
    ImGui::PushFont(g_small,kFlatFont*.82f);
    ImGui::PushStyleColor(ImGuiCol_Text,kMuted);
    ImGui::TextWrapped("%s",text);
    ImGui::PopStyleColor(); ImGui::PopFont();
}
bool button(const char* label,ImVec2 size,bool selected){
    if(!g_flat) return PaintedButton(label,size,selected);
    if(selected) {
        ImGui::PushStyleColor(ImGuiCol_Button,kBrass);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,kBrass);
        ImGui::PushStyleColor(ImGuiCol_Text,kKnob);
    }
    const bool pressed=ImGui::Button(label,size);
    if(selected) ImGui::PopStyleColor(3);
    return pressed;
}
bool slider(const char* id,float* value,float minimum,float maximum,const char* format,int* step){
    return g_flat?FlatSlider(id,value,minimum,maximum,format,step):PaintedSlider(id,value,minimum,maximum,format);
}
float stepped_value(float value,int direction,float minimum,float maximum,const char* format){
    return SteppedValue(value,direction,minimum,maximum,format);
}
float stepper_height(){return StepperHeight();}
bool section(const char* label){return g_flat?Heading(label,false):Section(label,false);}
void toggle(const char* id,bool* value){
    const float height=ImGui::GetFontSize()*1.2f, width=height*1.95f, frame=ImGui::GetFrameHeight();
    const ImVec2 pos=ImGui::GetCursorScreenPos(), end(pos.x+width,pos.y+frame);
    if(ImGui::InvisibleButton(id,ImVec2(width,frame),ImGuiButtonFlags_EnableNav)) *value=!*value;
    ImGui::RenderNavCursor(ImRect(pos,end),ImGui::GetItemID());
    auto* dl=ImGui::GetWindowDrawList();
    const float top=pos.y+(frame-height)*.5f, r=height*.5f;
    dl->AddRectFilled(ImVec2(pos.x,top),ImVec2(end.x,top+height),ImGui::GetColorU32(*value?kBrass:kOff),r);
    if(ImGui::IsItemHovered()) dl->AddRect(ImVec2(pos.x,top),ImVec2(end.x,top+height),ImGui::GetColorU32(kIvory),r,0,U(2));
    dl->AddCircleFilled(ImVec2(*value?end.x-r:pos.x+r,top+r),r*.74f,ImGui::GetColorU32(*value?kKnob:kIvory));
}
bool nav(const char* label,bool selected,float maxHeight){
    const float height=std::min(ImGui::GetFontSize()*1.75f,maxHeight), width=ImGui::GetContentRegionAvail().x;
    const ImVec2 a=ImGui::GetCursorScreenPos(), b(a.x+width,a.y+height);
    const bool pressed=ImGui::InvisibleButton(label,ImVec2(width,height),ImGuiButtonFlags_EnableNav);
    const bool hovered=ImGui::IsItemHovered();
    ImGui::RenderNavCursor(ImRect(a,b),ImGui::GetItemID());
    auto* dl=ImGui::GetWindowDrawList();
    const float round=ImGui::GetStyle().FrameRounding;
    if(selected||hovered) dl->AddRectFilled(a,b,ImGui::GetColorU32(selected?kSelected:kCard),round);
    if(selected) dl->AddRectFilled(ImVec2(a.x+U(5),a.y+height*.2f),ImVec2(a.x+U(11),b.y-height*.2f),
        ImGui::GetColorU32(kBrass),U(3));
    dl->AddText(ImVec2(a.x+U(22),a.y+(height-ImGui::GetFontSize())*.5f),
        ImGui::GetColorU32(selected||hovered?kIvory:kMuted),label);
    return pressed;
}
bool card_begin(const char* title,bool startOpen){
    ImGui::PushStyleColor(ImGuiCol_ChildBg,kCard);
    // AlwaysAutoResize: a card scrolled out of view still measures itself and submits its rows.
    ImGui::BeginChild(title,ImVec2(0,0),ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysAutoResize,
        ImGuiWindowFlags_NoScrollWithMouse); // the wheel over a card scrolls the page
    ImGui::PopStyleColor();
    const bool open=Heading(title,startOpen);
    if(!open && !startOpen) {
        const char* more="Show all";
        const ImVec2 a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax(), size=ImGui::CalcTextSize(more);
        // Only when the title leaves room for it.
        if(ImGui::GetFontSize()*2+ImGui::CalcTextSize(title).x+size.x<b.x-a.x)
            ImGui::GetWindowDrawList()->AddText(ImVec2(b.x-size.x-U(8),(a.y+b.y-size.y)*.5f),ImGui::GetColorU32(kMuted),more);
    }
    return open;
}
void card_end(){ImGui::EndChild();}
ImU32 bar_color(){return ImGui::GetColorU32(kBar);}
ImU32 line_color(){return ImGui::GetColorU32(kLine);}
ImVec4 accent_color(){return kBrass;}
float unit(float value){return U(value);}
bool assets_loaded(){return g_flat || (g_art.texture&&g_banner.texture&&g_button.texture&&g_selected.texture&&g_pipe.texture&&g_water.texture);}
void release_art(){for(Art* a:{&g_art,&g_banner,&g_button,&g_selected,&g_pipe,&g_water}) *a=Art{};g_artReleased=true;}
} // namespace bvr::b1r::menu::theme
