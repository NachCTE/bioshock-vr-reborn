#pragma once

// The BS2 F10 menu's catalogue: every player setting, its tab, section, tier and range.
// Shape copied from bioshock1r/menu_model.h and cut to the knobs BS2 has; the two stay
// apart (CLAUDE.md: per-game mods decoupled). No engine pointers, hooks or file I/O.
#include <cstddef>
#include <string>

namespace bvr::b2r::menu {
enum class Tab { Hands, Aim, Controls, Comfort, Display, Diagnostics };
enum class Level { Basic, Advanced, Debug };
enum class Kind { Toggle, Slider, Choice };
// Hand: one value per hand, edited through the hand selector. The right hand's
// position, rotation and aim land in the held weapon's profile (aim.cpp).
enum class Scope { Global, Hand };
enum class Setting {
    TextSize, ViewLevel, Height,
    HandForward, HandRight, HandUp, HandPitch, HandYaw, HandRoll,
    HandSize, WeaponSize, WeaponForward, WeaponRight, WeaponUp,
    ArmsMode, ShoulderHeight, ShoulderWidth, ShoulderForward, GameAnimations, WristTravel, ScaleViaHand, FlickerFix,
    Laser, AimDot, BeamLength, GameCrosshair,
    AimPitch, AimYaw, AimForward, AimRight, AimUp, BulletsFromHand,
    SnapTurn, SnapAngle, TurnSpeed, StickDeadzone, AmmoModifier,
    WorldScale, Ipd, BodyFollow, BodyRate, BodyDeadzone, InstantMoveDir,
    CineDrive, HideBars, SubtitlesInFrame,
    AutoFov, LensMatch, HideHelmet, HudDistance, HudWidth, HudHeight,
    Resolution, AutoStart, EffectsInFrame,
    Count
};
struct Spec {
    Setting id;
    const char* key;
    Tab tab;
    const char* section;
    Level level;
    const char* label;
    Kind kind;
    float min, max;
    const char* format;
    const char* choices; // double-NUL terminated, choice value starts at min
    Scope scope = Scope::Global;
    const char* help = nullptr;
};
struct Context {
    bool cameraHook = false; // the CalcView seam resolved
    bool tracking = false;   // the headset drives the camera
    std::string profile;     // the right hand's weapon profile, "-" when none
};
enum class Action { Recenter };
struct Backend {
    virtual ~Backend() = default;
    virtual float read(Setting id, int hand) const = 0;
    // Changes are live; commit is true for a toggle/choice or slider release.
    virtual void edit(Setting id, int hand, float value, bool commit) = 0;
    virtual Context context() const = 0;
    virtual void action(Action action) = 0;
    virtual void diagnostics() = 0;
    // Setting::Resolution's choices, which come from camera.cpp; nullptr past the last.
    virtual const char* resolution_label(int i) const = 0;
};
const Spec* specs(std::size_t& count);
const Spec& spec(Setting id);
const char* tab_name(Tab tab);
bool visible(const Spec& spec, Level level);
// Applicable but unavailable now: the reason, shown next to the control.
const char* disabled_reason(const Spec& spec, const Backend& backend);
} // namespace bvr::b2r::menu
