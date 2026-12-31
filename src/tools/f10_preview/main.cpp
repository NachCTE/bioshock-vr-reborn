// Offscreen proof of the PRODUCTION BS1 menu. No game, hooks, XR or user config.
#include "game/bioshock1r/menu_view.h"
#include "game/bioshock1r/menu_theme.h"
#include "game/bioshock1r/menu_preferences.h"
#include "game/bioshock1r/display_modes.h"
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_dx11.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <set>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace bvr::b1r::menu;
namespace {
int g_failed=0,g_checks=0;
void check(bool value,const char* message) {
    ++g_checks;
    if(!value) {++g_failed;std::printf("FAIL: %s\n",message);}
}
struct PreviewBackend final : Backend {
    std::array<std::array<float,2>,static_cast<size_t>(Setting::Count)> values{};
    Context ctx;
    Preferences saved;
    int saves=0,edits=0;
    bool dragHeld=false;
    Tab shown=Tab::Count;
    PreviewBackend() {
        std::size_t count;const auto* all=specs(count);
        for(std::size_t i=0;i<count;++i) {
            check(all[i].id==static_cast<Setting>(i),"catalogue indices match stable ids");
            values[i].fill(all[i].kind==Kind::Slider?(all[i].min+all[i].max)*.5f:all[i].min);
        }
        set(Setting::OutputWidth,2750);set(Setting::OutputHeight,2850);
        set(Setting::TextSize,1);set(Setting::ViewLevel,0);set(Setting::Height,9);
        set(Setting::SnapTurn,1);set(Setting::SnapAngle,45);set(Setting::TurnSpeed,1);
        set(Setting::AmmoModifier,1);set(Setting::AmmoStick,1);set(Setting::Swing,1);
        set(Setting::HandSize,1);set(Setting::WeaponSize,1);set(Setting::ArmLength,1);
        set(Setting::HandsArmsSize,.83f);set(Setting::ShoulderBarForward,-16);
        set(Setting::ShoulderBarRight,0);set(Setting::ShoulderBarUp,-25);
        set(Setting::ShoulderWidth,38.1f);set(Setting::WeaponFollowsHands,1);
        set(Setting::UpperArmLength,.71f);set(Setting::ForearmLength,1.13f);set(Setting::ShowArms,1);
        for(auto id:{Setting::HandPitch,Setting::HandYaw,Setting::HandRoll,Setting::HandGripForward,
                     Setting::HandGripRight,Setting::HandGripUp}) set(id,0);
        set(Setting::ElbowOut,.35f);set(Setting::BodyFollow,1);set(Setting::WorldScale,1);
        set(Setting::HudPanel,1);set(Setting::Reticle,1);set(Setting::Laser,1);
        set(Setting::HandMode,4);set(Setting::ArmSolver,1);
        ctx.handMode=4;ctx.maxHandMode=4;ctx.solverV2=true;ctx.hasSolverChoice=true;
        ctx.tracking=true;ctx.cameraHook=true;ctx.engineReady=true;ctx.profile="Pistol";ctx.profileHand=1;
    }
    void set(Setting id,float value) {values[static_cast<size_t>(id)].fill(value);}
    float read(Setting id,int hand) const override {return values[static_cast<size_t>(id)][hand==0?0:1];}
    void edit(Setting id,int hand,float value,bool commit) override {
        ++edits;
        if(hand<0) set(id,value);else values[static_cast<size_t>(id)][hand]=value;
        if(commit && is_player_setting(id)) {
            ++saves;saved.set({id,spec(id).scope==Scope::Global?-1:hand,spec(id).scope==Scope::Profile?ctx.profile:"",value});
        }
        if(id==Setting::HandMode) ctx.handMode=static_cast<int>(value);
        if(id==Setting::ArmSolver) ctx.solverV2=value!=0;
    }
    Context context() const override {return ctx;}
    void action(Action) override {}
    void page_shown(Tab tab) override {shown=tab;}
    void drag_panel(bool held) override {dragHeld=held;}
    // Labels without models, so the picture's card is laid out too.
    bool controller_preview(ControllerPreview& p) override {
        p.labels={{false,"Move","Left stick"},{false,"Plasmid","Left trigger"},{false,"First aid","X button"},
            {true,"Turn","Right stick"},{true,"Fire","Right trigger"},{true,"Jump","A button"}};
        return true;
    }
    ResolutionState resolution() const override {
        const float ratio[]={1.3f,1.5f,1.72f,2.f,3.f};
        const float scale=read(Setting::Upscaler,-1)==2?ratio[(int)read(Setting::DlssQuality,-1)]:1.f;
        const uint32_t w=(uint32_t)read(Setting::OutputWidth,-1),h=(uint32_t)read(Setting::OutputHeight,-1);
        return {2750,2850,((uint32_t)(w/scale+.5f))&~1u,((uint32_t)(h/scale+.5f))&~1u,w,h,false,"Applied live (preview fixture)"};
    }
    void temporal_status() override {
        const auto r=resolution();
        const int mode=bvr::b1r::display::mode_index((int)read(Setting::Upscaler,-1),(int)read(Setting::DlssQuality,-1));
        ImGui::Text("render %ux%u -> output %ux%u (%s)",r.renderW,r.renderH,r.outputW,r.outputH,bvr::b1r::display::kModeNames[mode]);
    }
    void diagnostics(Tab tab) override {
        if(tab==Tab::Debug && theme::section("Runtime status"))
            ImGui::TextUnformatted("Preview fixture / no game connected");
        if(tab==Tab::System) {
            ImGui::TextColored(theme::accent_color(),"Weapons");
            theme::button("Give all weapons");ImGui::SameLine();theme::button("Give all weapons, upgraded");
            theme::note("Preview fixture: the live panel is cheats.cpp.");
        }
    }
};
bool save_bmp(const std::filesystem::path& path,const unsigned char* data,int w,int h,int pitch) {
    FILE* f=nullptr;_wfopen_s(&f,path.c_str(),L"wb");if(!f)return false;
    BITMAPFILEHEADER fh{};BITMAPINFOHEADER ih{};
    ih.biSize=sizeof ih;ih.biWidth=w;ih.biHeight=-h;ih.biPlanes=1;ih.biBitCount=32;
    fh.bfType=0x4D42;fh.bfOffBits=sizeof fh+sizeof ih;fh.bfSize=fh.bfOffBits+w*h*4;
    fwrite(&fh,sizeof fh,1,f);fwrite(&ih,sizeof ih,1,f);
    std::vector<unsigned char> row(w*4);
    for(int y=0;y<h;++y) {
        for(int x=0;x<w;++x) {const auto* src=data+y*pitch+x*4;
            row[x*4]=src[2];row[x*4+1]=src[1];row[x*4+2]=src[0];row[x*4+3]=255;}
        fwrite(row.data(),1,row.size(),f);
    }
    return fclose(f)==0;
}
// Everything about a row but where the panel puts it: a regroup may change tab, section and label only.
uint32_t catalogue_hash() {
    uint32_t h=2166136261u;
    auto mix=[&](const void* data,size_t size) {
        for(size_t i=0;i<size;++i) h=(h^static_cast<const unsigned char*>(data)[i])*16777619u;
    };
    std::size_t count;const auto* all=specs(count);
    for(std::size_t i=0;i<count;++i) {
        const Spec& s=all[i];
        mix(&s.id,sizeof s.id);mix(s.key,strlen(s.key)+1);mix(&s.level,sizeof s.level);mix(&s.kind,sizeof s.kind);
        mix(&s.min,sizeof s.min);mix(&s.max,sizeof s.max);
        for(const char* c=s.choices;c&&*c;c+=strlen(c)+1) mix(c,strlen(c)+1);
        mix(&s.scope,sizeof s.scope);mix(&s.condition,sizeof s.condition);
    }
    return h;
}
void preference_tests() {
    std::printf("catalogue hash %08x\n",catalogue_hash());
    check(catalogue_hash()==0x94a54023u,"no key, level, kind, range, choice, scope or condition changed");
    Preferences p;
    check(p.set({Setting::SnapAngle,-1,"",45}),"player setting accepted");
    check(!p.set({Setting::HandMode,-1,"",4}),"Debug excluded from autosave");
    check(p.set({Setting::HandMode,-1,"",4},true),"Debug accepted only on explicit save");
    check(p.set({Setting::ModelPitch,1,"Pistol",-8}),"weapon-specific preference accepted");
    check(p.set({Setting::ModelPitch,1,"Shotgun",-2}),"second weapon remains separate");
    check(p.set({Setting::ShoulderRight,0,"",-16}),"left shoulder accepted");
    check(p.set({Setting::ShoulderRight,1,"",16}),"right shoulder accepted separately");
    check(!p.set({Setting::SnapAngle,-1,"",std::numeric_limits<float>::quiet_NaN()}),"NaN rejected");
    check(!p.set({Setting::SnapAngle,-1,"",999}),"out-of-range value rejected");
    check(!p.set({Setting::ModelPitch,1,"../invalid",8}),"invalid profile rejected");
    check(!p.set({Setting::ModelPitch,-1,"Pistol",8}),"profile edits require explicit hand");
    const std::string text=p.serialize();
    for(size_t i=0;i<text.size();++i) if(text[i]=='\n') check(i>0&&text[i-1]=='\r',"preferences use CRLF");
    Preferences roundtrip;check(roundtrip.parse(text)==0,"saved preferences parse without rejection");
    check(roundtrip.serialize()==text,"save/load roundtrip preserves values and profiles exactly");
    check(roundtrip.parse("P HandMode -1 - 3\nD SnapAngle -1 - 60\nP Nope -1 - 1\n")==3,"tier spoofing and unknown keys rejected");
    PreviewBackend b;
    check(!visible(spec(Setting::ArmTwist),Level::Debug,b.ctx),"mode 4 hides legacy arm controls");
    check(!visible(spec(Setting::ArmSolver),Level::Debug,b.ctx),"mode 4 hides ignored solver selector");
    check(!visible(spec(Setting::LatePosition),Level::Debug,b.ctx),"mode 4 hides old actor replay");
    b.ctx.handMode=3;
    check(!visible(spec(Setting::ArmTwist),Level::Debug,b.ctx),"v2 solver hides legacy twist");
    b.ctx.solverV2=false;
    check(visible(spec(Setting::ArmTwist),Level::Debug,b.ctx),"old solver retains relevant comparison");
    check(!visible(spec(Setting::ArmTwist),Level::Advanced,b.ctx),"legacy solver tuning excluded from Advanced");
    b.set(Setting::AmmoModifier,2);
    check(disabled_reason(spec(Setting::R3Jump),b,1)!=nullptr,"R3 conflict is explained");
    check(disabled_reason(spec(Setting::ModelPitch),b,0)!=nullptr,"wrong-hand profile editing disabled");
    check(disabled_reason(spec(Setting::EyeSeparation),b,-1)==nullptr,"eye separation is free without a headset value");
    b.ctx.headsetEyes=true;
    check(disabled_reason(spec(Setting::EyeSeparation),b,-1)!=nullptr,"eye separation only shows the headset's value");
}
}
int main(int argc,char** argv) {
    const int w=argc>1?atoi(argv[1]):1600,h=argc>2?atoi(argv[2]):900;
    const float textScale=argc>3?static_cast<float>(atof(argv[3])):1;
    const std::filesystem::path out=argc>4?argv[4]:"f10-preview";
    std::filesystem::create_directories(out);
    if(w<960||h<540)return 2;
    preference_tests();
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;D3D_FEATURE_LEVEL feature;
    HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,&feature,&context);
    if(FAILED(hr)) hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,&feature,&context);
    if(FAILED(hr))return 3;
    // The targets hold the largest display the placement test uses.
    const int tw=std::max(w,1920),th=std::max(h,1080);
    D3D11_TEXTURE2D_DESC desc{};desc.Width=tw;desc.Height=th;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target,staging;ComPtr<ID3D11RenderTargetView> rtv;
    if(FAILED(device->CreateTexture2D(&desc,nullptr,&target)) || FAILED(device->CreateRenderTargetView(target.Get(),nullptr,&rtv)))return 4;
    desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(device->CreateTexture2D(&desc,nullptr,&staging)))return 5;
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;
    io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;io.ConfigInputTrickleEventQueue=false;
    io.DisplaySize=ImVec2(static_cast<float>(w),static_cast<float>(h));io.DeltaTime=1.f/60;
    theme::set_flat(true);theme::initialize(device.Get());check(theme::assets_loaded(),"the flat look needs no artwork");
    ImGui_ImplDX11_Init(device.Get(),context.Get());
    PreviewBackend backend;backend.set(Setting::TextSize,textScale);
    ViewState state;std::vector<Hit> hits;bool layout=true,aligned=true;
    ViewOptions options{false,&hits,&layout};
    auto frame=[&](ImVec2 mouse=ImVec2(-1,-1),bool down=false) {
        io.AddMousePosEvent(mouse.x,mouse.y);io.AddMouseButtonEvent(0,down);
        ImGui_ImplDX11_NewFrame();ImGui::NewFrame();draw(backend,state,options);ImGui::Render();
        auto* rt=rtv.Get();context->OMSetRenderTargets(1,&rt,nullptr);
        const float black[]={0,0,0,1};context->ClearRenderTargetView(rt,black);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    };
    auto settle=[&] {for(int i=0;i<4;++i) frame();};
    auto find=[&](const std::string& name)->Hit {
        for(const auto& hit:hits)if(hit.name==name)return hit;
        return {"",{0,0},{0,0},0,true};
    };
    auto press=[&](ImVec2 point) {frame(point,false);frame(point,true);frame(point,false);frame();};
    auto reveal=[&](const std::string& name)->Hit {
        auto hit=find(name);check(!hit.name.empty(),("hit exists: "+name).c_str());
        if(hit.name.empty()) return hit;
        auto* window=ImGui::FindWindowByName(hit.window.c_str());
        while(window && window->ScrollMax.y<=0) window=window->ParentWindow; // cards do not scroll, the body does
        if(window) {
            ImGui::ScrollToRect(window,ImRect(hit.min,hit.max),ImGuiScrollFlags_KeepVisibleCenterY);
            frame();frame();hit=find(name);
        }
        return hit;
    };
    auto click=[&](const std::string& name) {
        const Hit hit=reveal(name);
        if(hit.name.empty()) return;
        press(ImVec2((hit.min.x+hit.max.x)*.5f,(hit.min.y+hit.max.y)*.5f));
    };
    // The - and + buttons are squares on either side of the rail (menu_theme's FlatSlider).
    auto nudge=[&](const std::string& name,int direction) {
        const Hit hit=reveal(name);
        const float reach=6*w/1600.f+(hit.max.y-hit.min.y)*.5f;
        press(ImVec2(direction>0?hit.max.x+reach:hit.min.x-reach,(hit.min.y+hit.max.y)*.5f));
    };
    auto save=[&](const std::string& name) {
        context->CopyResource(staging.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE map{};
        if(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map))) {
            check(save_bmp(out/(name+".bmp"),static_cast<const unsigned char*>(map.pData),w,h,map.RowPitch),"native render saved");
            context->Unmap(staging.Get(),0);
        }else check(false,"native render readback");
    };
    auto body_window=[&]()->ImGuiWindow* {
        for(ImGuiWindow* window:ImGui::GetCurrentContext()->Windows)
            if(const char* tail=std::strstr(window->Name,"/body_"); window->Active && tail && !std::strchr(tail+1,'/'))
                return window; // the body itself, not a card inside it
        return nullptr;
    };
    auto capture=[&](const std::string& name) {
        settle();
        std::size_t count;const auto* all=specs(count);
        for(std::size_t i=0;i<=count;++i) {
            const char* key=i<count?all[i].key:"TextSize";
            if(i<count && all[i].kind!=Kind::Slider) continue;
            const auto rail=find(key),text=find(std::string("label:")+key);
            if(rail.name.empty()||text.name.empty()) continue;
            // A wrapped label is centred on its rail; one line sits level with it.
            const float error=std::fabs((rail.min.y+rail.max.y-text.min.y-text.max.y)*.5f);
            if(error>3*w/1600.f) {
                if(aligned) std::printf("Alignment error: %s in %s, %.2f px\n",key,name.c_str(),error);
                aligned=false;
            }
        }
        save(name);
        if(auto* window=body_window(); window && window->ScrollMax.y>0) {
            const float max=window->ScrollMax.y;
            ImGui::SetScrollY(window,max);settle();save(name+"-bottom");
            ImGui::SetScrollY(window,0);settle();
        }
    };
    auto choose_level=[&](const char* name) {click("Options");click(std::string("level:")+name);};
    auto choose_tab=[&](Tab tab) {
        click(std::string("tab:")+tab_name(tab));frame();
        check(state.tab==tab && backend.shown==tab,"the sidebar selects the requested tab");
    };
    const char* const levels[]={"Basic","Advanced","Debug"};
    auto file_name=[](Tab tab) {
        std::string name=tab_name(tab);
        for(auto& c:name) if(c==' '||c=='&') c='_';
        return name;
    };
    // Every page as it opens: long cards closed.
    settle();
    check(!find("SnapAngle").name.empty(),"a short card starts open");
    for(int tier=0;tier<3;++tier) {
        backend.set(Setting::ViewLevel,static_cast<float>(tier));
        for(int tab=0;tab<static_cast<int>(tier==2?Tab::Count:Tab::Debug);++tab) {
            state.tab=static_cast<Tab>(tab);
            capture(file_name(state.tab)+"-"+levels[tier]);
        }
    }
    backend.set(Setting::ViewLevel,0);state.tab=Tab::Controls;settle();

    click("SnapTurn:0");
    check(backend.read(Setting::SnapTurn,-1)==0 && !find("TurnSpeed").name.empty() && find("SnapAngle").name.empty(),
          "Smooth shows only its applicable speed");
    click("SnapTurn:1");
    check(backend.read(Setting::SnapTurn,-1)==1,"native Snap button changes model");
    {
        const auto hit=find("SnapAngle");const float old=backend.read(Setting::SnapAngle,-1);int saves=backend.saves;
        const ImVec2 point(hit.min.x+(hit.max.x-hit.min.x)*.8f,(hit.min.y+hit.max.y)*.5f);
        frame(point,false);frame(point,true);
        check(backend.read(Setting::SnapAngle,-1)!=old,"native slider changes value");
        check(backend.saves==saves,"drag does not save every sample");
        frame(point,false);frame();check(backend.saves==saves+1,"slider saves on its own release");
        backend.set(Setting::SnapAngle,45);frame();
        saves=backend.saves;
        nudge("SnapAngle",1);
        const Hit rail=find("SnapAngle");
        check(rail.max.y-rail.min.y>=56*w/1600.f-1,"- and + are at least 2 degrees tall");
        check(backend.read(Setting::SnapAngle,-1)==46 && backend.saves==saves+1,"+ steps the slider once and saves once");
        nudge("SnapAngle",-1);
        check(backend.read(Setting::SnapAngle,-1)==45 && backend.saves==saves+2,"- steps the slider back and saves once");
    }
    {
        const auto hit=find("Drag to move");
        check(!hit.name.empty() && !backend.dragHeld,"the header has a free drag handle");
        const ImVec2 point((hit.min.x+hit.max.x)*.5f,(hit.min.y+hit.max.y)*.5f);
        frame(point,false);frame(point,true);frame(ImVec2(point.x+200,point.y+100),true);
        check(backend.dragHeld,"holding the header drags the panel, also once the pointer leaves it");
        frame(point,false);frame();check(!backend.dragHeld,"releasing ends the drag");
    }
    choose_level("Advanced");check(backend.read(Setting::ViewLevel,-1)==1,"Advanced tier selector");
    check(!find("StickDeadzone").name.empty(),"Advanced reveals deadzone");
    choose_tab(Tab::HudMenus);
    check(!find("HudDistance").name.empty(),"Advanced HUD placement exists");
    check(find("HudElement.Health").name.empty(),"a long card starts closed");
    click("section:HUD pieces");settle();
    check(!find("HudElement.Health").name.empty(),"Show all expands it in place");
    choose_level("Basic");check(find("HudDistance").name.empty(),"Basic hides advanced HUD sliders");
    choose_level("Debug");
    {
        const Hit last=find("tab:Debug");
        auto* sidebar=ImGui::FindWindowByName(last.window.c_str());
        check(sidebar && last.max.y<=sidebar->InnerClipRect.Max.y+1,"the last sidebar entry is not clipped");
    }
    choose_tab(Tab::Debug);
    check(find("section:Legacy arm solver").name.empty(),"mode 4 legacy sections absent from actual UI");
    choose_level("Basic");settle();
    check(state.tab==Tab::Controls && find("tab:Debug").name.empty(),"leaving Debug returns to Controls");

    options.expandSections=true;
    choose_tab(Tab::Graphics);settle();
    const auto method=find("section:Rendering method: Stereo or AFW");
    const auto resolution=find("section:Resolution (render size)");
    const auto dlss=find("section:Upscaling and anti-aliasing (DLSS)");
    check(!method.name.empty() && method.min.y<=resolution.min.y && resolution.min.y<dlss.min.y,
          "Graphics starts with method, resolution, then DLSS");
    check(!find("StereoMethod:0").name.empty() && !find("StereoMethod:2").name.empty() &&
          find("StereoMethod:1").name.empty(),"Basic exposes Stereo/AFW and hides AER");
    check(find("DlssQuality").name.empty(),"mode is hidden while DLSS is off");
    click("Upscaler");check(backend.read(Setting::Upscaler,-1)==1,"DLSS switch starts in DLAA");
    check(!find("DlssQuality").name.empty() && find("DlssModel").name.empty(),"Basic exposes mode and hides model");
    click("DlssQuality");click("DlssMode:3");
    check(backend.read(Setting::Upscaler,-1)==2 && backend.read(Setting::DlssQuality,-1)==3,
          "Mode Performance sends SR plus its existing saved quality value");
    click("SetResolution");
    check(backend.read(Setting::OutputWidth,-1)==2750 && backend.read(Setting::OutputHeight,-1)==2850,
          "Set resolution submits the preview's two output dimensions");
    click("StereoMethod:2");check(backend.read(Setting::StereoMethod,-1)==2,"AFW segment selects AFW live");
    choose_level("Advanced");check(!find("DlssModel").name.empty(),"Advanced exposes model");
    choose_level("Debug");check(!find("StereoMethod:1").name.empty(),"Debug exposes AER");

    // Both hands selected: - and + step each hand from its own value.
    backend.set(Setting::ViewLevel,1);choose_tab(Tab::Hands);settle();
    backend.values[static_cast<size_t>(Setting::HandPitch)]={10,-20};
    click("hand:Both");nudge("HandCalibTrimPitch",1);
    check(backend.read(Setting::HandPitch,0)==11 && backend.read(Setting::HandPitch,1)==-19,"+ with Both keeps each hand's own value");
    nudge("HandCalibTrimPitch",-1);
    check(backend.read(Setting::HandPitch,0)==10 && backend.read(Setting::HandPitch,1)==-20,"- with Both keeps each hand's own value");
    click("hand:Right");
    check(theme::stepped_value(1,1,.2f,4,"%.2fx")==1.04f && theme::stepped_value(0,1,-180,180,"%+.1f deg")==1 &&
          theme::stepped_value(0,1,-150,150,"%+.1f cm")==1,"steps follow the value's format");
    choose_tab(Tab::Aim);settle();
    check(find("ReticleSizeL").min.y>find("ReticleSize").min.y && find("ReticleSizeL").min.y<find("PlasmidSharedAim").min.y,
          "the two reticle sizes are drawn together");

    // Every row the model offers is on some page, at every level, in both hand modes.
    backend.set(Setting::Upscaler,2);
    for(int tier=0;tier<3;++tier) for(int mode:{4,2}) {
        backend.set(Setting::ViewLevel,static_cast<float>(tier));
        backend.ctx.handMode=mode;backend.ctx.solverV2=mode==4;
        std::set<std::string> seen;
        for(int snap=0;snap<2;++snap) {
            backend.set(Setting::SnapTurn,static_cast<float>(snap));
            for(int tab=0;tab<static_cast<int>(tier==2?Tab::Count:Tab::Debug);++tab) {
                state.tab=static_cast<Tab>(tab);settle();
                for(const auto& hit:hits) seen.insert(hit.name.substr(0,hit.name.find(':')));
            }
        }
        std::size_t count;const auto* all=specs(count);
        for(std::size_t i=0;i<count;++i) {
            const Spec& s=all[i];
            if(!*s.section || !visible(s,static_cast<Level>(tier),backend.context())) continue;
            if(s.tab==Tab::Debug && tier<2) continue; // the Debug page is the Debug level's
            if(!seen.count(s.key))
                check(false,("row on no page: "+std::string(s.key)+" at "+levels[tier]+", hand mode "+std::to_string(mode)).c_str());
            else ++g_checks;
        }
    }
    backend.ctx.handMode=4;backend.ctx.solverV2=true;backend.set(Setting::SnapTurn,1);
    // Every page with every card open.
    for(int tier=0;tier<3;++tier) {
        backend.set(Setting::ViewLevel,static_cast<float>(tier));
        for(int tab=0;tab<static_cast<int>(tier==2?Tab::Count:Tab::Debug);++tab) {
            state.tab=static_cast<Tab>(tab);
            capture(file_name(state.tab)+"-"+levels[tier]+"-open");
        }
    }
    backend.set(Setting::ViewLevel,0);state.tab=Tab::Comfort;settle();
    click("HeightPopup");settle();save("popup-height");
    // The Viewpoint card records "Height" too, so ask for the popup's.
    check(std::any_of(hits.begin(),hits.end(),[](const Hit& hit) {
              return hit.name=="Height" && hit.window.find("##Popup")!=std::string::npos;
          }) && !find("recenter:Standing").name.empty(),"the height popup opens");
    press(ImVec2(5,static_cast<float>(h)-5));
    check(layout,"the footer stays inside the window at every tier");
    check(aligned,"slider rails are vertically centered on their labels on every page");

    // The window is the canvas, whatever its size; the font follows its width.
    options.expandSections=false;state=ViewState{};
    for(const ImVec2 size:{ImVec2(1600,900),ImVec2(1920,1080),ImVec2(1600,900)}) {
        io.DisplaySize=size;settle();
        auto* window=ImGui::FindWindowByName("BioShock VR settings###B1RSettings");
        check(window && window->Pos.x==0 && window->Pos.y==0 && window->Size.x==size.x && window->Size.y==size.y,
              "the window equals the display");
        check(std::fabs(state.fontPixels-28.f*textScale*size.x/1600.f)<=1.f,"text tracks the canvas width");
    }
    check(backend.read(Setting::TextSize,-1)==textScale,"canvas changes preserve the saved text preference");
    check(layout,"canvas changes keep the footer inside the window");
    std::printf("PRODUCTION F10 VIEW | ImGui %s | %dx%d | text %.2f | %d checks, %d failures\n",
        IMGUI_VERSION,w,h,textScale,g_checks,g_failed);
    ImGui_ImplDX11_Shutdown();ImGui::DestroyContext();CoUninitialize();
    return g_failed?1:0;
}
