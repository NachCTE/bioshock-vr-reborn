// The F10 panel: header, category sidebar, two columns of cards and a footer, over the settings catalogue.
// It fills the display; the canvas's size and the panel's place in the headset are the core's.
#include "menu_view.h"
#include "menu_theme.h"
#include "display_modes.h"
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace bvr::b1r::menu {
namespace {
const ViewOptions* g_options = nullptr;
void record(const char* name, bool disabled = false) {
    if(g_options && g_options->hits) {
        const auto* ctx=ImGui::GetCurrentContext();
        g_options->hits->push_back({name,ImGui::GetItemRectMin(),ImGui::GetItemRectMax(),
            ctx->LastItemData.ID,disabled,ctx->CurrentWindow->Name});
    }
}
void tip(const char* text) {
    if(!ImGui::BeginTooltip()) return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize()*24);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}
// Puts the next item of this width at the right edge of the space left, where switches and segments sit.
void align_right(float width) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX()+std::max(0.f,ImGui::GetContentRegionAvail().x-width));
}
void label(const char* text,bool slider=false,const char* key=nullptr) {
    ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
    float controlOffset=0;
    if(slider) {
        const float railHeight=theme::stepper_height();
        const float textHeight=ImGui::CalcTextSize(text,nullptr,false,ImGui::GetContentRegionAvail().x).y;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY()+std::max(0.f,(railHeight-textHeight)*.5f));
        controlOffset=std::max(0.f,(textHeight-railHeight)*.5f);
    } else ImGui::AlignTextToFramePadding();
    ImGui::TextWrapped("%s",text);
    if(key) record((std::string("label:")+key).c_str());
    ImGui::TableSetColumnIndex(1);
    if(controlOffset) ImGui::SetCursorPosY(ImGui::GetCursorPosY()+controlOffset);
    ImGui::SetNextItemWidth(-1);
}
void send(Backend& backend,const Spec& s,int hand,float value,bool commit) {
    if(s.scope==Scope::Global) backend.edit(s.id,-1,value,commit);
    else if(hand==-1 && s.scope==Scope::Hand) {
        backend.edit(s.id,0,value,commit);backend.edit(s.id,1,value,commit);
    } else backend.edit(s.id,hand,value,commit);
}
// Rows the model shows but the panel leaves out while another choice makes them meaningless.
bool applies(const Backend& backend,const Spec& s) {
    const int upscaler = static_cast<int>(backend.read(Setting::Upscaler,-1));
    if((s.id==Setting::DlssQuality || s.id==Setting::DlssModel || s.id==Setting::DlssSharpen) && upscaler!=1 && upscaler!=2) return false;
    if(s.condition==Condition::Snap && !backend.read(Setting::SnapTurn,0)) return false;
    if(s.condition==Condition::Smooth && backend.read(Setting::SnapTurn,0)) return false;
    return true;
}
// Whether the choices fit side by side in the space left.
bool fits(const std::vector<const char*>& names) {
    float width=ImGui::GetStyle().ItemSpacing.x*(names.size()-1);
    for(const char* n:names) width+=ImGui::CalcTextSize(n).x+2*ImGui::GetStyle().FramePadding.x;
    return width<=ImGui::GetContentRegionAvail().x;
}
// One button per choice, side by side at the right edge when they fit, else stacked. `order` is the value shown at
// each place (-1 = not offered). Returns the value pressed, or -1.
int segments(const char* key,const std::vector<const char*>& names,const std::vector<int>& order,int current,
             bool disabled,const char* const* tips=nullptr) {
    std::vector<const char*> shown;
    for(int v:order) if(v>=0) shown.push_back(names[v]);
    const bool row=fits(shown);
    float total=ImGui::GetStyle().ItemSpacing.x*(shown.size()-1);
    for(const char* n:shown) total+=ImGui::CalcTextSize(n).x+2*ImGui::GetStyle().FramePadding.x;
    int pressed=-1;
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,theme::unit(10));
    ImGui::BeginGroup();
    if(row) align_right(total);
    bool first=true;
    for(int v:order) {
        if(v<0) continue;
        if(row && !first) ImGui::SameLine();
        first=false;
        ImGui::PushID(v);
        if(theme::button(names[v],ImVec2(row?0.f:-1.f,0),current==v)) pressed=v;
        ImGui::PopID();
        record((std::string(key)+":"+std::to_string(v)).c_str(),disabled);
        if(tips && ImGui::IsItemHovered()) tip(tips[v]);
    }
    ImGui::EndGroup();
    ImGui::PopStyleVar();
    return pressed;
}
void control(Backend& backend,const Spec& s,int hand) {
    if(!applies(backend,s)) return;
    const int upscaler = static_cast<int>(backend.read(Setting::Upscaler,-1));
    const int readHand=s.scope==Scope::Global?-1:(hand<0?1:hand);
    float value=backend.read(s.id,readHand);
    const char* reason=disabled_reason(s,backend,hand);
    ImGui::PushID(s.key);
    label(s.label,s.kind==Kind::Slider,s.key);
    ImGui::BeginDisabled(reason!=nullptr);
    bool changed=false,commit=false;
    int step=0; // a press of - or +
    if(s.id==Setting::Upscaler || s.kind==Kind::Toggle) {
        bool on=s.id==Setting::Upscaler?upscaler==1 || upscaler==2:value!=0;
        const bool before=on;
        align_right(ImGui::GetFontSize()*2.34f);
        theme::toggle("##value",&on);value=on?1.f:0.f;changed=commit=on!=before;
        record(s.key,reason!=nullptr);
    } else if(s.id==Setting::DlssQuality) {
        const int current=display::mode_index(upscaler,static_cast<int>(value));
        if(ImGui::BeginCombo("##value",display::kModeNames[current])) {
            for(int i=0;i<6;++i) {
                if(ImGui::Selectable(display::kModeNames[i],i==current)) {
                    if(i) send(backend,s,hand,static_cast<float>(display::kQualityOrder[i]),true);
                    send(backend,spec(Setting::Upscaler),hand,i?2.f:1.f,true);
                }
                record((std::string("DlssMode:")+std::to_string(i)).c_str());
                if(ImGui::IsItemHovered()) tip(display::kModeTips[i]);
            }
            ImGui::EndCombo();
        }
        record(s.key,reason!=nullptr);
    } else if(s.kind==Kind::Slider) {
        changed=theme::slider("##value",&value,s.min,s.max,s.format,&step);
        commit=step!=0 || ImGui::IsItemDeactivatedAfterEdit();
        record(s.key,reason!=nullptr);
        // Float-backed integer preferences retain integer semantics.
        if(s.id==Setting::LaserDots || s.id==Setting::SwingCooldown || s.id==Setting::SwingDelay ||
            s.id==Setting::ElbowSmoothing || s.id==Setting::SceneHold || s.id==Setting::EffectVertexLimit)
            value=std::round(value);
    } else {
        int current=static_cast<int>(value-s.min);
        std::vector<const char*> names;
        for(const char* p=s.choices;*p;p+=std::strlen(p)+1) names.push_back(p);
        const int count=std::min(static_cast<int>(s.max-s.min)+1,static_cast<int>(names.size()));
        names.resize(std::max(count,0));
        // Two choices are always buttons; three only when they fit side by side, else a combo like the longer lists.
        if(count==2 || (count==3 && fits(names))) {
            std::vector<int> order;
            for(int i=0;i<count;++i) order.push_back(s.id==Setting::SnapTurn?1-i:i); // Snap before Smooth
            const int pressed=segments(s.key,names,order,current,reason!=nullptr);
            if(pressed>=0) {current=pressed;changed=true;}
            if(count==3) record(s.key,reason!=nullptr);
        } else {
            const float room=ImGui::CalcItemWidth()-ImGui::GetFrameHeight()-ImGui::GetStyle().FramePadding.x;
            changed=ImGui::Combo("##value",&current,names.data(),count);
            record(s.key,reason!=nullptr);
            // A name the box cuts off is repeated in full below it.
            if(current>=0 && current<count && ImGui::CalcTextSize(names[current]).x>room) theme::note(names[current]);
        }
        if(changed) {value=static_cast<float>(current)+s.min;commit=true;}
    }
    ImGui::EndDisabled();
    if((changed||commit) && !reason) {
        // With both hands selected, - and + move each hand from its own value; a drag sets both to one.
        if(step && hand==-1 && s.scope==Scope::Hand) {
            for(int h=0;h<2;++h)
                backend.edit(s.id,h,theme::stepped_value(backend.read(s.id,h),step,s.min,s.max,s.format),true);
        } else send(backend,s,hand,value,commit);
    }
    if(reason) theme::note(reason);
    else if(s.id==Setting::LockOnDisabled) theme::note(s.help);
    else if(s.help && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) tip(s.help);
    ImGui::PopID();
}
void hand_selector(ViewState& state,const Context& context) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Edit hand");ImGui::SameLine();
    const float w=theme::unit(110);
    if(theme::button("Left",ImVec2(w,0),state.hand==0)) state.hand=0;
    record("hand:Left");ImGui::SameLine();
    if(theme::button("Right",ImVec2(w,0),state.hand==1)) state.hand=1;
    record("hand:Right");ImGui::SameLine();
    if(theme::button("Both",ImVec2(w,0),state.hand==-1)) state.hand=-1;
    record("hand:Both");
    if(state.tab!=Tab::HudMenus) {
        const std::string profile=context.profile.empty()?"No equipped profile":
            std::string(context.profileHand==0?"Plasmid profile: ":"Weapon profile: ")+context.profile;
        theme::note(profile.c_str());
    }
}
void rendering_method(Backend& backend,Level level) {
    static const char* const kTips[]={"Both eyes are drawn every game frame.",
        "One eye per game frame; a pair makes one headset frame.",
        "One eye per game frame; the other is rebuilt. Each frame goes to the headset."};
    const std::vector<const char*> names={"Stereo","Alternate eyes (AER)","Alternate frame warping (AFW) (experimental)"};
    const int pressed=segments("StereoMethod",names,{0,level==Level::Debug?1:-1,2},
        static_cast<int>(backend.read(Setting::StereoMethod,-1)),false,kTips);
    if(pressed>=0) backend.edit(Setting::StereoMethod,-1,static_cast<float>(pressed),true);
    record("StereoMethod");
}
void resolution_controls(Backend& backend,ViewState& state) {
    const auto r=backend.resolution();
    if(state.pixelPercent<=0 && r.referenceW && r.referenceH)
        state.pixelPercent=r.outputW && r.outputH ? 100.f*(static_cast<float>(r.outputW)/r.referenceW)*
            (static_cast<float>(r.outputH)/r.referenceH):100.f;
    ImGui::TextUnformatted("Total pixels (%)");ImGui::SetNextItemWidth(-1);
    int step=0;
    theme::slider("##RenderPixels",&state.pixelPercent,25.f,400.f,"%.0f%%",&step);record("RenderPixels");
    if(ImGui::IsItemHovered()) tip("100% is 2750 x 2850. Both axes scale together. Press Set resolution to apply.");
    uint32_t w=0,h=0;display::pixel_size(r.referenceW,r.referenceH,state.pixelPercent,&w,&h);
    ImGui::TextWrapped("Preview: %ux%u | now %ux%u",w,h,r.outputW,r.outputH);
    const bool disabled=r.busy || w<640 || h<480 || w>8192 || h>8192;
    ImGui::BeginDisabled(disabled);
    if(theme::button("Set resolution")) {
        backend.edit(Setting::OutputWidth,-1,static_cast<float>(w),true);
        backend.edit(Setting::OutputHeight,-1,static_cast<float>(h),true);
    }
    record("SetResolution",disabled);ImGui::EndDisabled();
    theme::note(r.status.c_str());
}
// Issue #79: both controllers side by side, each control's job in a column on its outer side, a line to the control.
void controller_picture(const ControllerPreview& p) {
    ImDrawList* dl=ImGui::GetWindowDrawList();
    const float W=ImGui::GetContentRegionAvail().x,col=W*.26f,pad=ImGui::GetStyle().ItemSpacing.x;
    const ImVec2 o=ImGui::GetCursorScreenPos();
    const ImVec2 img(o.x+col,o.y);const float iw=W-2*col,ih=iw*p.high;
    if(p.image) dl->AddImage(ImTextureRef(static_cast<ImTextureID>(p.image)),img,ImVec2(img.x+iw,img.y+ih));
    else theme::note("Your controllers show here once the headset's runtime provides their models (wake both controllers).");
    float bottom=p.image?ih:ImGui::GetItemRectMax().y-o.y;
    const ImU32 text=ImGui::GetColorU32(ImGuiCol_Text),dim=ImGui::GetColorU32(ImGuiCol_TextDisabled),line=ImGui::GetColorU32(ImGuiCol_SliderGrab);
    const float gap=ImGui::GetTextLineHeight()*.35f,wrap=col-pad;
    for(int side=0;side<2;++side) {
        std::vector<const ControllerLabel*> list;
        for(const auto& l:p.labels) if(l.right==(side==1)) list.push_back(&l);
        // Top to bottom by where each control is, so the lines do not cross; the unplaced ones last.
        std::stable_sort(list.begin(),list.end(),[&](const ControllerLabel* a,const ControllerLabel* b) {
            return (a->placed && p.image)!=(b->placed && p.image)?(a->placed && p.image):a->y<b->y;});
        const float x=side?img.x+iw+pad:o.x;
        float y=p.image?0:bottom+gap;
        for(const ControllerLabel* l:list) {
            const ImVec2 ms=ImGui::CalcTextSize(l->main.c_str(),nullptr,false,wrap),ss=ImGui::CalcTextSize(l->sub.c_str(),nullptr,false,wrap);
            const bool linked=l->placed && p.image;
            const float h=ms.y+ss.y;
            if(linked) y=std::max(y,l->y*ih-h*.5f);
            dl->AddText(nullptr,0,ImVec2(x,o.y+y),text,l->main.c_str(),nullptr,wrap);
            dl->AddText(nullptr,0,ImVec2(x,o.y+y+ms.y),dim,l->sub.c_str(),nullptr,wrap);
            if(linked) {
                const ImVec2 at(img.x+l->x*iw,img.y+l->y*ih),end(side?x-pad*.5f:x+wrap+pad*.5f,o.y+y+ms.y*.5f);
                dl->AddLine(end,at,line,1.5f);dl->AddCircleFilled(at,3.f,line);
            }
            y+=h+gap;
        }
        bottom=std::max(bottom,y);
    }
    ImGui::Dummy(ImVec2(W,bottom-(ImGui::GetCursorScreenPos().y-o.y)));
}
// s86f: Dishonored's hand rows (its MpTrimPanel): move or turn the selected hand the way
// the player sees it, a fixed step per press, held to repeat; the backend converts each
// press into the hand's stored trim at that instant.
void hand_rows(Backend& backend,const ViewState& state) {
    static int stepIx=1;
    static const float kStepCm[3]={.2f,.5f,2.f},kStepDeg[3]={.5f,2.f,5.f};
    static const char* kStepName[3]={"Fine","Normal","Coarse"};
    const float w=(ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().ItemSpacing.x)/3;
    for(int i=0;i<3;++i) {
        if(i) ImGui::SameLine();
        if(theme::button(kStepName[i],ImVec2(w,0),stepIx==i)) stepIx=i;
    }
    theme::note(stepIx==0?"0.2 cm or 0.5 degrees per press.":stepIx==1?"0.5 cm or 2 degrees per press.":"2 cm or 5 degrees per press.");
    struct Row { const char* neg; const char* pos; bool rot; int axis; };
    static const Row kRows[6]={{"Move left","Move right",false,0},{"Move down","Move up",false,2},{"Move back","Move forward",false,1},
                               {"Pitch down","Pitch up",true,1},{"Yaw left","Yaw right",true,0},{"Roll left","Roll right",true,2}};
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat,true);
    for(int r=0;r<6;++r) {
        ImGui::PushID(r);
        for(int sgn=0;sgn<2;++sgn) {
            if(sgn) ImGui::SameLine();
            const float bw=(ImGui::GetContentRegionAvail().x-(sgn?0:ImGui::GetStyle().ItemSpacing.x))/(sgn?1:2);
            if(theme::button(sgn?kRows[r].pos:kRows[r].neg,ImVec2(bw,0))) {
                const float amt=(sgn?1.f:-1.f)*(kRows[r].rot?kStepDeg[stepIx]:kStepCm[stepIx]);
                if(state.hand==-1) {backend.hand_step(0,kRows[r].rot,kRows[r].axis,amt);backend.hand_step(1,kRows[r].rot,kRows[r].axis,amt);}
                else backend.hand_step(state.hand,kRows[r].rot,kRows[r].axis,amt);
            }
            record((std::string("step:")+(sgn?kRows[r].pos:kRows[r].neg)).c_str());
        }
        ImGui::PopID();
    }
    ImGui::PopItemFlag();
    theme::note("Hold a button to repeat. Saved at once. Anything held moves with the hand.");
}
// Settings backup. A restore applies at the next launch.
void backup_buttons(Backend& backend,const Context& context) {
    struct Choice { const char* label; const char* ask; Action action; bool enabled; };
    const Choice choices[]={
        {"Restore defaults","Replace ALL settings and calibration with the defaults?\nApplies when the game next starts.",
            Action::RestoreDefaults,true},
        {"Create backup",context.hasBackup?"Replace the previous backup with the current settings?":
            "Save a copy of the current settings?",Action::BackupSettings,true},
        {"Restore backup","Replace the settings with the backup?\nApplies when the game next starts.",
            Action::RestoreBackup,context.hasBackup}};
    for(const auto& c:choices) {
        ImGui::PushID(c.label);
        ImGui::BeginDisabled(!c.enabled);
        if(theme::button(c.label,ImVec2(-1,0))) ImGui::OpenPopup("confirm");
        record(c.label);
        ImGui::EndDisabled();
        if(ImGui::BeginPopupModal("confirm",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar)) {
            ImGui::TextUnformatted(c.ask);
            if(theme::button("Yes")) {backend.action(c.action);ImGui::CloseCurrentPopup();}
            ImGui::SameLine();if(theme::button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
}
const char* const kControllers="Your controllers";
const char* const kMoveHand="Move the hand (as you see it)";
const char* const kResolution="Resolution (render size)";
const char* const kBackup="Settings backup";
const char* const kCheats="Cheats";
const char* const kTools="Status, captures and storage";
// Each tab's cards, in order. A section missing here is never drawn (the preview checks every row is reached).
const std::vector<const char*>& cards_of(Tab tab) {
    static const std::vector<const char*> kCards[static_cast<int>(Tab::Count)]={
        {"Turning","Controller shortcuts","Buttons","Motion wrench","Holster","Grab and hand-over","Eye tracking"},
        {"Viewpoint","Movement","Camera motion","World scale","Cutscenes and special cameras"},
        {"Hand and weapon size",kMoveHand,"Arms","Steadiness","Hands in the world","Research camera","Stored values (palm frame)",
         "Hand position","Hand rotation","Grip pivot","Arm visibility and game animations"},
        {"Weapon and plasmid dial","Reload","Two-handed grip","Recoil and haptics","Dual plasmids","Gun + plasmid","Plasmid effect"},
        {"Aim style","Aim color","Reticle","Aim laser","Reticle visibility","Aim origin and alignment"},
        {"HUD placement","HUD pieces","HUD on the hands","Adjust a piece","Menus","Flat screen for menus and loading"},
        {"Rendering method: Stereo or AFW",kResolution,"Upscaling and anti-aliasing (DLSS)","Field of view","Temporal diagnostics"},
        {kBackup,"Startup","Main menu"},
        {"Hand implementation","Arm solver","Legacy arm solver","Legacy hand drive","Legacy render lock","Aim implementation",
         "Projection calibration","Runtime switches","Movement diagnostics","Scene detection","HUD routing","Animation snapshots"},
    };
    return kCards[static_cast<int>(tab)];
}
struct Card { const char* name; int rows; bool perHand; };
void card(Backend& backend,ViewState& state,Level level,const Context& context,const Card& c) {
    // A long card starts closed.
    if(g_options->expandSections) ImGui::SetNextItemOpen(true,ImGuiCond_Once);
    const bool open=theme::card_begin(c.name,c.rows<=8);
    record((std::string("section:")+c.name).c_str());
    if(open) {
        const std::string name=c.name;
        if(name==kMoveHand) hand_rows(backend,state);
        if(name==kBackup) backup_buttons(backend,context);
        if(name=="Rendering method: Stereo or AFW") rendering_method(backend,level);
        if(name==kResolution) resolution_controls(backend,state);
        std::size_t count=0;const Spec* all=specs(count);
        if(c.rows && ImGui::BeginTable("settings",2,ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("label",0,.40f);ImGui::TableSetupColumn("value",0,.60f);
            for(std::size_t i=0;i<count;++i) {
                const Spec& s=all[i];
                if(s.id==Setting::StereoMethod || s.tab!=state.tab || name!=s.section || !visible(s,level,context)) continue;
                // Two shoulder rows carry the labels of any position: say what they move.
                if((s.id==Setting::ShoulderForward || s.id==Setting::ShoulderBarForward)) {
                    ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
                    theme::note("Shoulder position");
                }
                // The two reticle sizes are drawn together; their rows stand apart in the catalogue.
                if(s.id==Setting::ReticleSizeL) continue;
                control(backend,s,state.hand);
                if(s.id==Setting::ReticleSize && visible(spec(Setting::ReticleSizeL),level,context))
                    control(backend,spec(Setting::ReticleSizeL),state.hand);
            }
            ImGui::EndTable();
        }
        if(name=="Upscaling and anti-aliasing (DLSS)") backend.temporal_status();
        if(name=="Turning") theme::note(backend.read(Setting::SnapTurn,0)?
            "One stick push turns you by a fixed angle.":"Hold the stick to turn continuously.");
        if(name=="Controller shortcuts") {
            const int modifier=static_cast<int>(backend.read(Setting::AmmoModifier,0));
            const bool left=backend.read(Setting::AmmoStick,0)!=0;
            if((modifier==1&&!left)||(modifier==4&&left))
                theme::note("Choose the opposite stick: one thumb cannot use its thumbrest and stick together.");
            if(backend.read(Setting::StickSwap,0)!=0)
                theme::note("Sticks swapped: in these rows, left is the stick you walk with (your right) and right the one you turn with.");
        }
        if(name=="Grip pivot") theme::note("Changes where the model pivots. Hand position changes where it sits.");
        if(name=="Flat screen for menus and loading") {
            if(theme::button("Recenter screen")) backend.action(Action::RecenterScreen);
            record("RecenterScreen");
        }
    }
    theme::card_end();
}
void draw_page(Backend& backend,ViewState& state,Level level,const Context& context,float text) {
    backend.page_shown(state.tab);
    // The controller picture needs the whole width, so it sits above the two columns.
    if(state.tab==Tab::Controls) {
        ControllerPreview p;
        if(backend.controller_preview(p)) {
            ImGui::SetNextItemOpen(true,ImGuiCond_Once); // the picture is what the tab opens on
            const bool open=theme::card_begin(kControllers,true);
            record((std::string("section:")+kControllers).c_str());
            if(open) {
                if(level==Level::Debug) backend.controller_preview_tuning();
                controller_picture(p);
            }
            theme::card_end();
        }
    }
    std::size_t count=0;const Spec* all=specs(count);
    std::vector<Card> cards;
    for(const char* name:cards_of(state.tab)) {
        Card c{name,0,false};
        for(std::size_t i=0;i<count;++i) {
            const Spec& s=all[i];
            if(s.tab!=state.tab || std::strcmp(name,s.section) || !visible(s,level,context) || !applies(backend,s)) continue;
            ++c.rows;
            if(s.scope!=Scope::Global) c.perHand=true;
        }
        const bool moveHand=name==kMoveHand && context.handMode>=4;
        if(moveHand) c.perHand=true;
        if(c.rows || moveHand || name==kResolution || name==kBackup) cards.push_back(c);
    }
    std::size_t selector=cards.size(); // the hand selector sits above the first card it changes
    for(std::size_t i=0;i<cards.size();++i) if(cards[i].perHand) {selector=i;break;}
    const float gap=theme::unit(16);
    const int columns=(ImGui::GetContentRegionAvail().x-gap)*.5f>=theme::unit(520)*text?2:1;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,ImVec2(gap*.5f,0));
    if(ImGui::BeginTable("cards",columns,ImGuiTableFlags_SizingStretchSame)) {
        for(int column=0;column<columns;++column) {
            ImGui::TableNextColumn();
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,ImVec2(theme::unit(5),theme::unit(4)));
            for(std::size_t i=column;i<cards.size();i+=columns) {
                if(i==selector) hand_selector(state,context);
                card(backend,state,level,context,cards[i]);
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
    // The adapter's own tools, over the full width: their buttons do not fit a column.
    if(state.tab!=Tab::System && state.tab!=Tab::Debug) return;
    const bool open=theme::card_begin(state.tab==Tab::System?kCheats:kTools,true);
    record((std::string("section:")+(state.tab==Tab::System?kCheats:kTools)).c_str());
    if(open) backend.diagnostics(state.tab);
    if(open && state.tab==Tab::Debug) {
        theme::note("Debug changes last for this session unless explicitly saved.");
        if(theme::button("Save debug defaults")) ImGui::OpenPopup("Save debug defaults?");
        record("SaveDebugDefaults");
        if(ImGui::BeginPopupModal("Save debug defaults?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Save the current applicable Debug switches for future launches?");
            if(theme::button("Save")) {backend.action(Action::SaveDebugDefaults);ImGui::CloseCurrentPopup();}
            ImGui::SameLine();if(theme::button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    theme::card_end();
}
void height_popup(Backend& backend,const Context& context,float height) {
    if(!ImGui::BeginPopup("Height offset")) return;
    ImGui::TextUnformatted("Height offset");ImGui::SetNextItemWidth(theme::unit(540));
    ImGui::BeginDisabled(!context.engineReady);
    int step=0;
    bool changed=theme::slider("##height",&height,-150,150,"%+.0f cm",&step);
    bool commit=step!=0 || ImGui::IsItemDeactivatedAfterEdit();record("Height");
    ImGui::EndDisabled();
    if(changed||commit) backend.edit(Setting::Height,-1,height,commit);
    theme::note("Adjust your viewpoint height without changing world scale.");
    // 2026-12-15: the recenter mode sits here, next to Recenter (also Comfort > Viewpoint).
    ImGui::Dummy(ImVec2(0,theme::unit(4)));
    ImGui::TextUnformatted("Recenter mode");
    const int standing=backend.read(Setting::RecenterMode,-1)!=0?1:0;
    ImGui::BeginDisabled(!context.engineReady);
    for(int i=0;i<2;++i) {
        const char* name=i==0?"Seated":"Standing";
        if(ImGui::Selectable(name,standing==i,ImGuiSelectableFlags_NoAutoClosePopups))
            backend.edit(Setting::RecenterMode,-1,static_cast<float>(i),true);
        record((std::string("recenter:")+name).c_str());
    }
    ImGui::EndDisabled();
    theme::note(standing?"Recenter keeps your height. Stand up and press Recenter once after choosing Standing.":
                         "Recenter also sets your height from the posture you press it in.");
    ImGui::EndPopup();
}
// Title, the drag handle over the free space, then Recenter, Height, level and Close. Returns whether it is held.
bool header(Backend& backend,const Context& context,Level level,float barHeight) {
    const ImVec2 origin=ImGui::GetWindowPos();
    const float width=ImGui::GetWindowSize().x, pad=theme::unit(18), frame=ImGui::GetFrameHeight();
    const float gap=ImGui::GetStyle().ItemSpacing.x, top=(barHeight-frame)*.5f;
    ImDrawList* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin,ImVec2(origin.x+width,origin.y+barHeight),theme::bar_color(),
        ImGui::GetStyle().WindowRounding,ImDrawFlags_RoundCornersTop);
    dl->AddLine(ImVec2(origin.x,origin.y+barHeight),ImVec2(origin.x+width,origin.y+barHeight),theme::line_color(),theme::unit(2));
    ImGui::PushFont(nullptr,ImGui::GetStyle().FontSizeBase*1.35f);
    ImGui::SetCursorPos(ImVec2(pad,(barHeight-ImGui::GetFontSize())*.5f));
    ImGui::TextColored(theme::accent_color(),"BIOSHOCK VR");
    const float titleEnd=pad+ImGui::GetItemRectSize().x;
    ImGui::PopFont();

    const float height=backend.read(Setting::Height,-1);
    char heightCaption[64];std::snprintf(heightCaption,sizeof heightCaption,"Height %+.0f cm###height",height);
    const char* levelName=level==Level::Basic?"Basic":level==Level::Advanced?"Advanced":"Debug";
    char levelCaption[48];std::snprintf(levelCaption,sizeof levelCaption,"%s###level",levelName);
    const char* captions[]={"Recenter",heightCaption,levelCaption,"Close"};
    float widths[4],total=gap*3;
    for(int i=0;i<4;++i) {
        widths[i]=ImGui::CalcTextSize(captions[i],nullptr,true).x+theme::unit(36);
        total+=widths[i];
    }
    float x=width-pad-total;
    // The popups hang from the bar's right end, clear of their buttons.
    const ImVec2 popupAt(origin.x+width-pad,origin.y+barHeight);

    bool held=false;
    const float dragFrom=titleEnd+gap*2, dragWidth=x-gap*2-dragFrom;
    if(dragWidth>0) {
        ImGui::SetCursorPos(ImVec2(dragFrom,0));
        ImGui::InvisibleButton("Drag to move",ImVec2(dragWidth,barHeight));
        record("Drag to move");
        held=ImGui::IsItemActive();
        const char* hint="Drag to move";
        const ImVec2 size=ImGui::CalcTextSize(hint), a=ImGui::GetItemRectMin();
        if(size.x<=dragWidth) dl->AddText(ImVec2(a.x,a.y+(barHeight-size.y)*.5f),
            ImGui::GetColorU32(held||ImGui::IsItemHovered()?ImGuiCol_Text:ImGuiCol_TextDisabled),hint);
    }
    for(int i=0;i<4;++i) {
        ImGui::SetCursorPos(ImVec2(x,top));
        const bool pressed=theme::button(captions[i],ImVec2(widths[i],0));
        x+=widths[i]+gap;
        if(i==0) {record("Recenter");if(pressed) backend.action(Action::Recenter);}
        else if(i==1) {
            record("HeightPopup");
            if(pressed) ImGui::OpenPopup("Height offset");
            ImGui::SetNextWindowPos(popupAt,ImGuiCond_Always,ImVec2(1,0));
            height_popup(backend,context,height);
        }
        else if(i==2) {
            record("Options");
            if(pressed) ImGui::OpenPopup("Options level");
            ImGui::SetNextWindowPos(popupAt,ImGuiCond_Always,ImVec2(1,0));
            if(ImGui::BeginPopup("Options level")) {
                for(int n=0;n<3;++n) {
                    const char* name=n==0?"Basic":n==1?"Advanced":"Debug";
                    if(ImGui::Selectable(name,static_cast<int>(level)==n))
                        backend.edit(Setting::ViewLevel,-1,static_cast<float>(n),true);
                    record((std::string("level:")+name).c_str());
                }
                ImGui::EndPopup();
            }
        } else {
            // Closes the panel from inside it, for players without the stick chord or B in mind.
            record("Close");if(pressed) backend.action(Action::Close);
        }
    }
    return held;
}
}
void draw(Backend& backend,ViewState& state,const ViewOptions& options) {
    g_options=&options;
    if(options.hits) options.hits->clear();
    const auto context=backend.context();
    const auto level=static_cast<Level>(std::clamp(static_cast<int>(backend.read(Setting::ViewLevel,-1)),0,2));
    const float text=std::clamp(backend.read(Setting::TextSize,-1),.8f,1.5f);
    if(level!=Level::Debug && state.tab==Tab::Debug) state.tab=Tab::Controls;
    const ImVec2 display=ImGui::GetIO().DisplaySize;
    theme::begin(display.x/1600.f,text);
    ImGui::SetNextWindowPos(ImVec2(0,0));
    ImGui::SetNextWindowSize(display);
    const ImGuiWindowFlags flags=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoResize|
        ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoSavedSettings;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    const bool shown=ImGui::Begin("BioShock VR settings###B1RSettings",nullptr,flags);
    ImGui::PopStyleVar();
    bool held=false;
    if(shown) {
        state.fontPixels=ImGui::GetFontSize();
        const float pad=theme::unit(18), frame=ImGui::GetFrameHeight();
        const float headerHeight=frame+theme::unit(24);
        held=header(backend,context,level,headerHeight);

        std::string status=context.notice;
        if(!context.cameraHook) status="Camera hook unavailable - game settings cannot be applied yet.";
        else if(!context.tracking && status.empty()) status="Headset tracking unavailable.";
        if(status.empty()) status="Player settings save automatically. F10 closes.";
        if(!theme::assets_loaded()) status+=" Some menu artwork could not be loaded.";
        // The slider's place does not depend on the text size, so it cannot slide away while it is dragged.
        const float sliderX=theme::unit(230), sliderWidth=theme::unit(520), statusX=sliderX+sliderWidth+theme::unit(30);
        ImGui::PushFont(nullptr,ImGui::GetStyle().FontSizeBase*.82f);
        const float statusHeight=ImGui::CalcTextSize(status.c_str(),nullptr,false,std::max(1.f,display.x-statusX-pad)).y;
        ImGui::PopFont();
        const float stepper=theme::stepper_height();
        const float footerHeight=std::max(stepper,statusHeight)+theme::unit(20);
        const float bodyHeight=std::max(theme::unit(50),display.y-headerHeight-footerHeight);

        float sideWidth=theme::unit(300);
        for(int i=0;i<static_cast<int>(Tab::Count);++i)
            sideWidth=std::max(sideWidth,ImGui::CalcTextSize(tab_name(static_cast<Tab>(i))).x+theme::unit(56));
        const ImVec2 origin=ImGui::GetWindowPos();
        ImDrawList* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(origin.x,origin.y+headerHeight+theme::unit(1)),
            ImVec2(origin.x+sideWidth,origin.y+headerHeight+bodyHeight),theme::bar_color());
        dl->AddLine(ImVec2(origin.x+sideWidth,origin.y+headerHeight),ImVec2(origin.x+sideWidth,origin.y+headerHeight+bodyHeight),
            theme::line_color(),theme::unit(2));

        ImGui::SetCursorPos(ImVec2(0,headerHeight));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(theme::unit(12),theme::unit(12)));
        const bool side=ImGui::BeginChild("tabs",ImVec2(sideWidth,bodyHeight),ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();
        if(side) {
            const int tabs=static_cast<int>(level==Level::Debug?Tab::Count:Tab::Debug);
            // Every entry fits, at any text size.
            const float each=(ImGui::GetContentRegionAvail().y-ImGui::GetStyle().ItemSpacing.y*(tabs-1))/tabs;
            for(int i=0;i<tabs;++i) {
                const auto tab=static_cast<Tab>(i);
                if(theme::nav(tab_name(tab),state.tab==tab,each)) state.tab=tab;
                record((std::string("tab:")+tab_name(tab)).c_str());
            }
        }
        ImGui::EndChild();

        ImGui::SetCursorPos(ImVec2(sideWidth+theme::unit(2),headerHeight+theme::unit(2)));
        ImGui::PushID(tab_name(state.tab)); // each page keeps its own scroll
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(pad,theme::unit(14)));
        const bool body=ImGui::BeginChild("body",ImVec2(display.x-sideWidth-theme::unit(2),bodyHeight-theme::unit(4)),
            ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::PopStyleVar();
        if(body) draw_page(backend,state,level,context,text);
        ImGui::EndChild();ImGui::PopID();

        const float footerTop=headerHeight+bodyHeight;
        dl->AddRectFilled(ImVec2(origin.x,origin.y+footerTop),ImVec2(origin.x+display.x,origin.y+display.y),
            theme::bar_color(),ImGui::GetStyle().WindowRounding,ImDrawFlags_RoundCornersBottom);
        dl->AddLine(ImVec2(origin.x,origin.y+footerTop),ImVec2(origin.x+display.x,origin.y+footerTop),theme::line_color(),theme::unit(2));
        const float row=footerTop+(footerHeight-stepper)*.5f;
        ImGui::SetCursorPos(ImVec2(pad,row+(stepper-ImGui::GetFontSize())*.5f));
        ImGui::TextUnformatted("Text size");record("label:TextSize");
        ImGui::SetCursorPos(ImVec2(sliderX,row));
        ImGui::SetNextItemWidth(sliderWidth);
        float percent=text*100.f;
        int step=0;
        const bool changed=theme::slider("##text",&percent,80,150,"%.0f%%",&step);
        const bool commit=step!=0 || ImGui::IsItemDeactivatedAfterEdit();record("TextSize");
        if(changed||commit) backend.edit(Setting::TextSize,-1,percent/100.f,commit);
        ImGui::SetCursorPos(ImVec2(statusX,footerTop+(footerHeight-statusHeight)*.5f));
        ImGui::PushTextWrapPos(display.x-pad);
        theme::note(status.c_str());
        ImGui::PopTextWrapPos();
        if(options.layoutValid)
            *options.layoutValid &= statusX<display.x-pad && ImGui::GetItemRectMax().y<=origin.y+display.y+1 &&
                ImGui::GetItemRectMax().x<=origin.x+display.x+1 && footerTop<display.y;
    }
    backend.drag_panel(held);
    ImGui::End();theme::end();g_options=nullptr;
}
} // namespace bvr::b1r::menu
