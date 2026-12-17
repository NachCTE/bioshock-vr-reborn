#include "menu_model.h"
#include <cassert>
#include <iterator>

namespace bvr::b2r::menu {
namespace {
using S = Setting; using T = Tab; using L = Level; using K = Kind; using P = Scope;
// Stable keys name the setting in the log; labels may change freely.
// ORDER = the Setting enum's order: spec(id) indexes this table (static_assert'ed below).
constexpr Spec kSpecs[] = {
    {S::TextSize,"TextSize",T::Display,"",L::Basic,"Text size",K::Slider,.8f,1.5f,"%.0f%%",nullptr},
    {S::ViewLevel,"ViewLevel",T::Display,"",L::Basic,"Options",K::Choice,0,2,nullptr,"Basic\0Advanced\0Debug\0"},
    {S::Height,"Height",T::Comfort,"",L::Basic,"Height offset",K::Slider,-150,150,"%+.0f cm",nullptr},

    {S::HandForward,"HandForward",T::Hands,"Hand position",L::Basic,"Forward / backward",K::Slider,-60,60,"%+.1f cm",nullptr,P::Hand,
        "Right hand: saved for the weapon you hold. Left hand: one value for every plasmid."},
    {S::HandRight,"HandRight",T::Hands,"Hand position",L::Basic,"Right / left",K::Slider,-60,60,"%+.1f cm",nullptr,P::Hand},
    {S::HandUp,"HandUp",T::Hands,"Hand position",L::Basic,"Up / down",K::Slider,-60,60,"%+.1f cm",nullptr,P::Hand},
    {S::HandPitch,"HandPitch",T::Hands,"Hand rotation",L::Basic,"Tilt",K::Slider,-180,180,"%+.1f deg",nullptr,P::Hand},
    {S::HandYaw,"HandYaw",T::Hands,"Hand rotation",L::Basic,"Turn",K::Slider,-180,180,"%+.1f deg",nullptr,P::Hand},
    {S::HandRoll,"HandRoll",T::Hands,"Hand rotation",L::Basic,"Roll",K::Slider,-180,180,"%+.1f deg",nullptr,P::Hand},
    {S::HandSize,"HandSize",T::Hands,"Hand and weapon size",L::Basic,"Hand size",K::Slider,.2f,4,"%.2fx",nullptr,P::Hand,
        "The hand's size on its own; world scale does not change it."},
    {S::WeaponSize,"WeaponSize",T::Hands,"Hand and weapon size",L::Basic,"Weapon size",K::Slider,.3f,2.5f,"%.2fx",nullptr,P::Global,
        "Saved for the weapon you hold. 1 is the game's own size."},
    {S::WeaponForward,"WeaponForward",T::Hands,"Weapon in the hand",L::Advanced,"Forward / backward",K::Slider,-30,30,"%+.1f cm",nullptr,P::Global,
        "Moves the weapon against the hand. Saved for the weapon you hold."},
    {S::WeaponRight,"WeaponRight",T::Hands,"Weapon in the hand",L::Advanced,"Right / left",K::Slider,-30,30,"%+.1f cm",nullptr},
    {S::WeaponUp,"WeaponUp",T::Hands,"Weapon in the hand",L::Advanced,"Up / down",K::Slider,-30,30,"%+.1f cm",nullptr},
    {S::ArmsMode,"ArmsMode",T::Hands,"Arms",L::Basic,"Arms",K::Choice,0,2,nullptr,"Game animation\0Follow the hands\0Hidden\0",P::Global,
        "Follow the hands: the arms move with your controllers. Hidden: hands only. Game animation: the game's frozen arm pose."},
    {S::ShoulderHeight,"ShoulderHeight",T::Hands,"Arms",L::Advanced,"Shoulder height",K::Slider,-50,0,"%+.0f cm",nullptr,P::Global,
        "Where the followed arms meet the body, from your eyes. Lower it if the shoulders cut into the view."},
    {S::ShoulderWidth,"ShoulderWidth",T::Hands,"Arms",L::Advanced,"Shoulder width",K::Slider,5,35,"%.0f cm",nullptr},
    {S::ShoulderForward,"ShoulderForward",T::Hands,"Arms",L::Advanced,"Shoulder forward / back",K::Slider,-30,20,"%+.0f cm",nullptr},
    {S::GameAnimations,"GameAnimations",T::Hands,"Arms",L::Advanced,"Game animations on the hands",K::Toggle,0,1,nullptr,nullptr,P::Global,
        "Melee and reload animations play on the tracked hands."},
    {S::WristTravel,"WristTravel",T::Hands,"Arms",L::Advanced,"Wrist travel in animations",K::Slider,0,1,"%.2f",nullptr,P::Global,
        "0 keeps the wrist on the controller; 1 lets the animation move it."},
    {S::ScaleViaHand,"ScaleViaHand",T::Hands,"Arms",L::Debug,"Scale the weapon through the hand",K::Toggle,0,1,nullptr,nullptr,P::Global,
        "The old weapon scale path: parts of some weapons grow as the hand shrinks."},
    {S::FlickerFix,"FlickerFix",T::Hands,"Arms",L::Debug,"Left-eye flicker fix",K::Toggle,0,1},

    {S::Laser,"Laser",T::Aim,"Aim aids",L::Basic,"Aim laser",K::Toggle,0,1,nullptr,nullptr,P::Hand},
    {S::AimDot,"AimDot",T::Aim,"Aim aids",L::Basic,"Aim dot",K::Toggle,0,1,nullptr,nullptr,P::Hand},
    {S::BeamLength,"BeamLength",T::Aim,"Aim aids",L::Basic,"Laser and dot distance",K::Slider,.5f,8,"%.1f m",nullptr},
    {S::GameCrosshair,"GameCrosshair",T::Aim,"Aim aids",L::Basic,"Show the game's crosshair",K::Toggle,0,1},
    {S::AimPitch,"AimPitch",T::Aim,"Aim alignment",L::Advanced,"Aim tilt",K::Slider,-30,30,"%+.1f deg",nullptr,P::Hand,
        "Where the shots and the laser go, against the hand."},
    {S::AimYaw,"AimYaw",T::Aim,"Aim alignment",L::Advanced,"Aim turn",K::Slider,-30,30,"%+.1f deg",nullptr,P::Hand},
    {S::AimForward,"AimForward",T::Aim,"Aim alignment",L::Advanced,"Origin forward / backward",K::Slider,-60,60,"%+.1f cm",nullptr,P::Hand},
    {S::AimRight,"AimRight",T::Aim,"Aim alignment",L::Advanced,"Origin right / left",K::Slider,-60,60,"%+.1f cm",nullptr,P::Hand},
    {S::AimUp,"AimUp",T::Aim,"Aim alignment",L::Advanced,"Origin up / down",K::Slider,-60,60,"%+.1f cm",nullptr,P::Hand},
    {S::BulletsFromHand,"BulletsFromHand",T::Aim,"Aim alignment",L::Advanced,"Shots start at the hand",K::Toggle,0,1,nullptr,nullptr,P::Global,
        "Off: shots start at your eyes, as in the flat game."},

    {S::SnapTurn,"SnapTurn",T::Controls,"Turning",L::Basic,"Turn style",K::Choice,0,1,nullptr,"Smooth\0Snap\0"},
    {S::SnapAngle,"SnapAngle",T::Controls,"Turning",L::Basic,"Turn angle",K::Slider,15,90,"%.0f deg",nullptr},
    {S::TurnSpeed,"TurnSpeed",T::Controls,"Turning",L::Basic,"Turn speed",K::Slider,.2f,3,"%.2fx",nullptr},
    {S::StickDeadzone,"StickDeadzone",T::Controls,"Turning",L::Advanced,"Stick deadzone",K::Slider,0,.4f,"%.2f",nullptr},
    {S::AmmoModifier,"AmmoModifier",T::Controls,"Controller shortcuts",L::Basic,"Ammo selection modifier",K::Choice,0,2,nullptr,
        "Stick click\0Thumbrest\0Either\0",P::Global,"Hold it and flick the stick to change ammo."},

    {S::WorldScale,"WorldScale",T::Comfort,"Viewpoint",L::Basic,"World scale",K::Slider,.5f,2,"%.2fx",nullptr,P::Global,
        "Above 1 the world looks bigger, below 1 smaller."},
    {S::Ipd,"Ipd",T::Comfort,"Viewpoint",L::Advanced,"Rendered eye separation",K::Slider,50,75,"%.1f mm",nullptr,P::Global,
        "Changes the rendered eye offsets, not the headset's own IPD."},
    {S::BodyFollow,"BodyFollow",T::Comfort,"Movement",L::Basic,"Walk toward your view",K::Toggle,0,1,nullptr,nullptr,P::Global,
        "Pushing the stick forward walks where you look."},
    {S::BodyRate,"BodyRate",T::Comfort,"Movement",L::Advanced,"Body turning response",K::Slider,0,10,"%.2f /s",nullptr,P::Global,
        "Zero follows immediately."},
    {S::BodyDeadzone,"BodyDeadzone",T::Comfort,"Movement",L::Advanced,"Head-turn deadzone",K::Slider,0,60,"%.1f deg",nullptr},
    {S::InstantMoveDir,"InstantMoveDir",T::Comfort,"Movement",L::Advanced,"Walk follows fast head turns",K::Toggle,0,1},
    {S::CineDrive,"CineDrive",T::Comfort,"Cutscenes",L::Basic,"Head movement",K::Choice,0,2,nullptr,
        "Headset controls view\0Game camera\0Game camera + look around\0"},
    {S::HideBars,"HideBars",T::Comfort,"Cutscenes",L::Basic,"Hide cinematic black borders",K::Toggle,0,1},
    {S::SubtitlesInFrame,"SubtitlesInFrame",T::Comfort,"Cutscenes",L::Advanced,"Subtitles in the picture",K::Toggle,0,1},

    {S::AutoFov,"AutoFov",T::Display,"Field of view",L::Basic,"Fill the headset view",K::Toggle,0,1,nullptr,nullptr,P::Global,
        "Sets the game's FOV from your headset so the picture reaches the edges of the lenses."},
    {S::LensMatch,"LensMatch",T::Display,"Field of view",L::Advanced,"Weapon drawn with the world's FOV",K::Toggle,0,1,nullptr,nullptr,P::Global,
        "Off: the game draws the weapon through its own narrow lens, and it swings twice as far as your head."},
    {S::HideHelmet,"HideHelmet",T::Display,"Field of view",L::Basic,"Hide the Big Daddy helmet",K::Toggle,0,1,nullptr,nullptr,P::Global,
        "At a wide FOV the porthole ring covers most of the view."},
    {S::HudDistance,"HudDistance",T::Display,"HUD panel",L::Basic,"Distance",K::Slider,.3f,5,"%.2f m",nullptr},
    {S::HudWidth,"HudWidth",T::Display,"HUD panel",L::Basic,"Width",K::Slider,.3f,4,"%.2f m",nullptr},
    {S::HudHeight,"HudHeight",T::Display,"HUD panel",L::Basic,"Height offset",K::Slider,-2,2,"%+.2f m",nullptr},
    {S::Resolution,"Resolution",T::Display,"Render resolution",L::Advanced,"Render size",K::Choice,0,5,nullptr,nullptr,P::Global,
        "Applies at once and is kept for the next launch. Larger is sharper and slower."},
    {S::AutoStart,"AutoStart",T::Display,"Startup",L::Advanced,"Start VR automatically",K::Toggle,0,1},
    {S::EffectsInFrame,"EffectsInFrame",T::Display,"Startup",L::Debug,"Screen effects in the picture",K::Toggle,0,1},
};
static_assert(std::size(kSpecs) == static_cast<std::size_t>(S::Count));
constexpr bool rows_in_enum_order() {
    for (std::size_t i = 0; i < std::size(kSpecs); ++i)
        if (static_cast<std::size_t>(kSpecs[i].id) != i) return false;
    return true;
}
static_assert(rows_in_enum_order(), "kSpecs rows must be in Setting enum order");
} // namespace
const Spec* specs(std::size_t& count) { count = std::size(kSpecs); return kSpecs; }
const Spec& spec(Setting id) {
    const auto index = static_cast<std::size_t>(id);
    assert(index < std::size(kSpecs) && kSpecs[index].id == id);
    return kSpecs[index];
}
const char* tab_name(Tab tab) {
    const char* names[] = {"Hands","Aim","Controls","Comfort","Display","Diagnostics"};
    return names[static_cast<int>(tab)];
}
bool visible(const Spec& s, Level level) {
    return s.level <= level;
}
const char* disabled_reason(const Spec& s, const Backend& b) {
    if (s.id == S::TextSize || s.id == S::ViewLevel) return nullptr;
    if (!b.context().cameraHook) return "Waiting for the game's camera hook.";
    if ((s.id == S::BodyRate || s.id == S::BodyDeadzone || s.id == S::InstantMoveDir) && !b.read(S::BodyFollow, -1))
        return "Turn on Walk toward your view to adjust this.";
    if ((s.id == S::ShoulderHeight || s.id == S::ShoulderWidth || s.id == S::ShoulderForward) && b.read(S::ArmsMode, -1) != 1.0f)
        return "Set Arms to Follow the hands to adjust this.";
    if (s.id == S::WristTravel && !b.read(S::GameAnimations, -1))
        return "Turn on Game animations on the hands to adjust this.";
    return nullptr;
}
} // namespace bvr::b2r::menu
