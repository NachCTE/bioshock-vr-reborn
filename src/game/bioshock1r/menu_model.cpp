#include "menu_model.h"
#include <cassert>
#include <cmath>

namespace bvr::b1r::menu {
namespace {
using S = Setting; using T = Tab; using L = Level; using K = Kind;
using P = Scope; using C = Condition;
constexpr const char* kHudAnchors = "On the HUD panel\0Hidden\0In the world\0Left hand\0Right hand\0";
constexpr const char* kHudPromptAnchors = "On the HUD panel\0Hidden\0In the world\0Left hand\0Right hand\0At the thing\0";
constexpr const char* kHudScreens = "Flat screen (as before)\0On the HUD panel\0In the world\0";
#define BVR_HUD_COUNT(n, label, help) +1
constexpr int kHudPieceCount = 0 BVR_HUD_PIECES(BVR_HUD_COUNT);
#undef BVR_HUD_COUNT
// Stable keys are also the on-disk schema. Labels may change without losing settings.
constexpr Spec kSpecs[] = {
    {S::TextSize,"TextSize",T::Graphics,"",L::Basic,"Text size",K::Slider,0.8f,1.5f,"%.0f%%",nullptr},
    {S::ViewLevel,"ViewLevel",T::Graphics,"",L::Basic,"Options",K::Choice,0,2,nullptr,"Basic\0Advanced\0Debug\0"},
    {S::Height,"Height",T::Comfort,"Viewpoint",L::Basic,"Height offset",K::Slider,-150,150,"%+.0f cm",nullptr,P::Global,C::Always,"At 0 your eyes are 128 cm above the floor. For your own height, sitting or standing: your height in cm minus 140, then Recenter. Crouching ignores a raise."},
    {S::HandSize,"HandSize",T::Hands,"Hand and weapon size",L::Basic,"Hand size",K::Slider,.2f,4,"%.2fx",nullptr,P::Hand,C::LegacyHands},
    {S::WeaponSize,"WeaponSize",T::Hands,"Hand and weapon size",L::Basic,"Weapon size",K::Slider,.2f,4,"%.2fx",nullptr,P::Global,C::SkeletalWeapon,"Changes skeletal weapons; the rigid wrench does not use this scale path."},
    {S::PlaceForward,"PlaceForward",T::Hands,"Hand position",L::Basic,"Forward / backward",K::Slider,-60,60,"%+.1f cm",nullptr,P::Profile,C::LegacyHands},
    {S::PlaceRight,"PlaceRight",T::Hands,"Hand position",L::Basic,"Right / left",K::Slider,-60,60,"%+.1f cm",nullptr,P::Profile,C::LegacyHands},
    {S::PlaceUp,"PlaceUp",T::Hands,"Hand position",L::Basic,"Up / down",K::Slider,-60,60,"%+.1f cm",nullptr,P::Profile,C::LegacyHands},
    {S::ModelPitch,"ModelPitch",T::Hands,"Hand rotation",L::Basic,"Tilt",K::Slider,-180,180,"%+.1f deg",nullptr,P::Profile,C::LegacyHands},
    {S::ModelYaw,"ModelYaw",T::Hands,"Hand rotation",L::Basic,"Turn",K::Slider,-180,180,"%+.1f deg",nullptr,P::Profile,C::LegacyHands},
    {S::ModelRoll,"ModelRoll",T::Hands,"Hand rotation",L::Basic,"Roll",K::Slider,-180,180,"%+.1f deg",nullptr,P::Profile,C::LegacyHands},
    {S::GripForward,"GripForward",T::Hands,"Grip pivot",L::Advanced,"Forward / backward",K::Slider,-100,100,"%+.1f cm",nullptr,P::Profile,C::LegacyHands},
    {S::GripRight,"GripRight",T::Hands,"Grip pivot",L::Advanced,"Right / left",K::Slider,-100,100,"%+.1f cm",nullptr,P::Profile,C::LegacyHands},
    {S::GripUp,"GripUp",T::Hands,"Grip pivot",L::Advanced,"Up / down",K::Slider,-100,100,"%+.1f cm",nullptr,P::Profile,C::LegacyHands},
    {S::ShoulderForward,"ShoulderForward",T::Hands,"Arms",L::Basic,"Forward / backward",K::Slider,-60,60,"%+.1f cm",nullptr,P::Hand,C::LegacyHands},
    {S::ShoulderRight,"ShoulderRight",T::Hands,"Arms",L::Basic,"Right / left",K::Slider,-60,60,"%+.1f cm",nullptr,P::Hand,C::LegacyHands},
    {S::ShoulderUp,"ShoulderUp",T::Hands,"Arms",L::Basic,"Up / down",K::Slider,-80,40,"%+.1f cm",nullptr,P::Hand,C::LegacyHands},
    {S::ArmLength,"ArmLength",T::Hands,"Arms",L::Basic,"Arm length",K::Slider,.5f,1.5f,"%.2fx",nullptr,P::Global,C::LegacyHands},
    {S::ElbowOut,"ElbowOut",T::Hands,"Arms",L::Basic,"Elbows outward",K::Slider,0,1,"%.2f",nullptr},
    {S::Reticle,"Reticle",T::Aim,"Reticle",L::Basic,"Show the reticle",K::Toggle,0,1},
    {S::ReticleDistance,"ReticleDistance",T::Aim,"Reticle",L::Debug,"Reticle distance",K::Slider,.5f,20,"%.1f m",nullptr,P::Global,C::Reticle},
    {S::ReticleSize,"ReticleSize",T::Aim,"Reticle",L::Basic,"Reticle size (right hand)",K::Slider,.1f,3,"%.2f deg",nullptr,P::Global,C::Reticle},
    {S::Laser,"Laser",T::Aim,"Aim laser",L::Basic,"Show the aim laser",K::Toggle,0,1},
    {S::LaserDots,"LaserDots",T::Aim,"Aim laser",L::Advanced,"Laser dots",K::Slider,1,8,"%.0f",nullptr,P::Global,C::Laser},
    {S::LaserReach,"LaserReach",T::Aim,"Aim laser",L::Debug,"Laser reach",K::Slider,1,20,"%.1f m",nullptr,P::Global,C::Laser},
    {S::LaserSize,"LaserSize",T::Aim,"Aim laser",L::Advanced,"Laser size",K::Slider,.1f,3,"%.2f deg",nullptr,P::Global,C::Laser},
    {S::GameCrosshair,"GameCrosshair",T::Aim,"Reticle visibility",L::Advanced,"Show the game's crosshair",K::Toggle,0,1},
    {S::HideUnarmedReticle,"HideUnarmedReticle",T::Aim,"Reticle visibility",L::Advanced,"Hide reticle with empty hands",K::Toggle,0,1},
    {S::HideSceneReticle,"HideSceneReticle",T::Aim,"Reticle visibility",L::Advanced,"Hide reticle during cutscenes",K::Toggle,0,1},
    // 2026-10-19: the aim is locked to the barrel (aim.cpp barrel_locked) - these trims apply only
    // with "Shots leave the barrel" or "Aim along the barrel" turned off, so they are debug-only.
    {S::AimPitch,"AimPitch",T::Aim,"Aim origin and alignment",L::Debug,"Tilt",K::Slider,-90,90,"%+.1f deg",nullptr,P::Profile},
    {S::AimYaw,"AimYaw",T::Aim,"Aim origin and alignment",L::Debug,"Turn",K::Slider,-90,90,"%+.1f deg",nullptr,P::Profile},
    {S::AimForward,"AimForward",T::Aim,"Aim origin and alignment",L::Debug,"Forward / backward",K::Slider,-30,30,"%+.1f cm",nullptr,P::Profile},
    {S::AimRight,"AimRight",T::Aim,"Aim origin and alignment",L::Debug,"Right / left",K::Slider,-30,30,"%+.1f cm",nullptr,P::Profile},
    {S::AimUp,"AimUp",T::Aim,"Aim origin and alignment",L::Debug,"Up / down",K::Slider,-30,30,"%+.1f cm",nullptr,P::Profile},
    {S::SnapTurn,"SnapTurn",T::Controls,"Turning",L::Basic,"Turn style",K::Choice,0,1,nullptr,"Smooth\0Snap\0"},
    {S::SnapAngle,"SnapAngle",T::Controls,"Turning",L::Basic,"Turn angle",K::Slider,15,90,"%.0f deg",nullptr,P::Global,C::Snap},
    {S::TurnSpeed,"TurnSpeed",T::Controls,"Turning",L::Basic,"Turn speed",K::Slider,.2f,3,"%.2fx",nullptr,P::Global,C::Smooth},
    {S::StickDeadzone,"StickDeadzone",T::Controls,"Turning",L::Advanced,"Stick deadzone",K::Slider,0,.4f,"%.2f",nullptr},
    {S::AmmoModifier,"AmmoModifier",T::Controls,"Controller shortcuts",L::Basic,"Ammo selection modifier",K::Choice,0,4,nullptr,"Off\0Right thumbrest\0Right-stick click\0Left grip\0Left thumbrest\0"},
    {S::AmmoStick,"AmmoStick",T::Controls,"Controller shortcuts",L::Basic,"Ammo selection stick",K::Choice,0,1,nullptr,"Right stick\0Left stick\0"},
    {S::R3Jump,"R3Jump",T::Controls,"Controller shortcuts",L::Basic,"Right-stick click jumps",K::Toggle,0,1,nullptr,nullptr,P::Global,C::R3Free},
    {S::StickSwap,"StickSwap",T::Controls,"Controller shortcuts",L::Basic,"Walk with the right stick",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"For left-handed play: walk with the right stick and turn with the left. Each stick takes its click and its thumbrest along, so in the stick settings on this tab, left means the stick you walk with and right the one you turn with. The button icons follow from the next launch."},
    {S::Swing,"Swing",T::Controls,"Motion wrench",L::Basic,"Swing to attack",K::Toggle,0,1},
    {S::SwingSpeed,"SwingSpeed",T::Controls,"Motion wrench",L::Basic,"Swing speed needed",K::Slider,.2f,5,"%.2f m/s",nullptr,P::Global,C::Swing},
    {S::SwingCooldown,"SwingCooldown",T::Controls,"Motion wrench",L::Basic,"Time between swings",K::Slider,100,1500,"%.0f ms",nullptr,P::Global,C::Swing},
    {S::SwingDelay,"SwingDelay",T::Controls,"Motion wrench",L::Advanced,"Attack delay",K::Slider,0,500,"%.0f ms",nullptr,P::Global,C::Swing},
    {S::BodyFollow,"BodyFollow",T::Comfort,"Movement",L::Basic,"Walk toward your view",K::Toggle,0,1},
    {S::BodyRate,"BodyRate",T::Comfort,"Movement",L::Advanced,"Body turning response",K::Slider,0,10,"%.2f /s",nullptr,P::Global,C::BodyFollow,"Zero follows immediately."},
    {S::BodyDeadzone,"BodyDeadzone",T::Comfort,"Movement",L::Advanced,"Head-turn deadzone",K::Slider,0,60,"%.1f deg",nullptr,P::Global,C::BodyFollow},
    {S::RemoveBob,"RemoveBob",T::Comfort,"Camera motion",L::Basic,"Remove camera shake and head bob",K::Toggle,0,1},
    {S::Vignette,"Vignette",T::Comfort,"Camera motion",L::Basic,"Narrow the view while moving",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"A dark ring closes in while you walk or turn with a stick and opens again when you stop."},
    {S::VignetteStrength,"VignetteStrength",T::Comfort,"Camera motion",L::Basic,"Narrowing strength",K::Slider,0,1,"%.2f",nullptr,P::Global,C::Vignette},
    {S::WorldScale,"WorldScale",T::Comfort,"World scale",L::Basic,"World scale",K::Slider,.5f,2,"%.2fx",nullptr},
    {S::ViewForward,"ViewForward",T::Comfort,"Viewpoint",L::Advanced,"Forward / backward",K::Slider,-80,80,"%+.1f cm",nullptr},
    {S::CineDrive,"CineDrive",T::Comfort,"Cutscenes and special cameras",L::Advanced,"Head movement",K::Choice,0,2,nullptr,"Headset controls view\0Game camera\0Game camera + look around\0"},
    {S::HideBars,"HideBars",T::Comfort,"Cutscenes and special cameras",L::Advanced,"Hide cinematic black borders",K::Toggle,0,1},
    {S::SceneTurning,"SceneTurning",T::Comfort,"Cutscenes and special cameras",L::Advanced,"Allow turning during cutscenes",K::Toggle,0,1},
    {S::SceneTurnRate,"SceneTurnRate",T::Comfort,"Cutscenes and special cameras",L::Advanced,"Cutscene turn speed",K::Slider,15,180,"%.0f deg/s",nullptr},
    {S::SceneRecentre,"SceneRecentre",T::Comfort,"Cutscenes and special cameras",L::Advanced,"When the scene turns your view",K::Choice,0,2,nullptr,"Keep my turn offset\0Gradually return to scene\0Return immediately\0"},
    {S::RotationFollow,"RotationFollow",T::Comfort,"Cutscenes and special cameras",L::Advanced,"Follow game camera rotation",K::Choice,0,2,nullptr,"All axes\0Horizontal only\0Neither\0",P::Global,C::GameOwnsView},
    {S::HudPanel,"HudPanel",T::HudMenus,"HUD placement",L::Basic,"HUD on its own panel",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Turning this off changes HUD routing; it does not hide the game's interface."},
    {S::HudDistance,"HudDistance",T::HudMenus,"HUD placement",L::Advanced,"Distance",K::Slider,.3f,5,"%.2f m",nullptr},
    {S::HudWidth,"HudWidth",T::HudMenus,"HUD placement",L::Advanced,"Width",K::Slider,.3f,4,"%.2f m",nullptr},
    {S::HudHeight,"HudHeight",T::HudMenus,"HUD placement",L::Advanced,"Height offset",K::Slider,-2,2,"%+.2f m",nullptr},
    {S::HudSpread,"HudSpread",T::HudMenus,"HUD placement",L::Basic,"Spread to the edges",K::Slider,0,.8f,"%.2f m",nullptr,P::Global,C::Always,"Moves the pieces at the panel's left and right edges (health, EVE, ammo, objective, money ...) out toward the edges of your view, keeping their size, each side turned to face you. 0: where the game draws them. A piece you moved yourself keeps its own place."},
    {S::HudSpreadY,"HudSpreadY",T::HudMenus,"HUD placement",L::Basic,"Spread up and down",K::Slider,0,.8f,"%.2f m",nullptr,P::Global,C::Always,"Moves the same edge pieces up (the top ones: health, EVE, objective) and down (the bottom ones: ammo, money, audio log), keeping their size, each turned to face you. 0: where the game draws them."},
    {S::CustomFov,"CustomFov",T::Graphics,"Field of view",L::Basic,"Custom gameplay FOV",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Enabling custom FOV disables forced headset FOV. Changes affect gameplay, not menus."},
    {S::GameFov,"GameFov",T::Graphics,"Field of view",L::Basic,"Gameplay FOV",K::Slider,75,150,"%.0f deg",nullptr,P::Global,C::CustomFov},
    {S::EyeCant,"EyeCant",T::Graphics,"Field of view",L::Advanced,"Turn each eye's camera (experimental)",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Renders each eye toward the middle of its own field of view, with fewer degrees. Lower the render resolution to gain speed. Needs both eyes every frame (not AER or AFW); sets the gameplay FOV itself."},
    {S::ScreenPlacement,"ScreenPlacement",T::HudMenus,"Flat screen for menus and loading",L::Advanced,"Screen placement",K::Choice,0,2,nullptr,"Anchor when opened\0Follow head\0Recenter origin\0"},
    {S::ScreenHeight,"ScreenHeight",T::HudMenus,"Flat screen for menus and loading",L::Advanced,"Height offset",K::Slider,-2,2,"%+.2f m",nullptr},
    {S::ScreenWidth,"ScreenWidth",T::HudMenus,"Flat screen for menus and loading",L::Advanced,"Width",K::Slider,.5f,5,"%.2f m",nullptr},
    {S::AutoStart,"AutoStart",T::System,"Startup",L::Advanced,"Start VR automatically",K::Toggle,0,1},
    {S::HandMode,"HandMode",T::Debug,"Hand implementation",L::Debug,"Hand implementation",K::Choice,4,4,nullptr,"Controllers\0"},
    {S::HandEnabled,"HandEnabled",T::Debug,"Hand implementation",L::Debug,"Drive hands from controllers",K::Toggle,0,1},
    {S::ArmSolver,"ArmSolver",T::Debug,"Arm solver",L::Debug,"Arm solver",K::Choice,0,1,nullptr,"Legacy\0Dishonored\0",P::Global,C::SolverChoice},
    {S::ArmTwist,"ArmTwist",T::Debug,"Legacy arm solver",L::Debug,"Arm twist limit",K::Slider,0,180,"%.0f deg",nullptr,P::Global,C::LegacySolver},
    {S::HumerusTwist,"HumerusTwist",T::Debug,"Legacy arm solver",L::Debug,"Humerus twist limit",K::Slider,0,180,"%.0f deg",nullptr,P::Global,C::LegacySolver},
    {S::WristFollow,"WristFollow",T::Debug,"Legacy arm solver",L::Debug,"Elbow follows wrist",K::Slider,0,1,"%.2f",nullptr,P::Global,C::LegacySolver},
    {S::ElbowSmoothing,"ElbowSmoothing",T::Debug,"Legacy arm solver",L::Debug,"Elbow smoothing",K::Slider,0,500,"%.0f ms",nullptr,P::Global,C::LegacySolver},
    {S::LatePosition,"LatePosition",T::Debug,"Legacy hand drive",L::Debug,"Replay actor position after tick",K::Toggle,0,1,nullptr,nullptr,P::Global,C::LegacyHands},
    {S::GripRoll,"GripRoll",T::Debug,"Hand implementation",L::Debug,"Grip offset follows wrist roll",K::Toggle,0,1},
    {S::ModelAimPose,"ModelAimPose",T::Debug,"Legacy hand drive",L::Debug,"Align model to aim pose",K::Toggle,0,1,nullptr,nullptr,P::Global,C::HandPoseChoice},
    {S::HideInactive,"HideInactive",T::Hands,"Arm visibility and game animations",L::Advanced,"Hide inactive hand",K::Toggle,0,1,nullptr,nullptr,P::Global,C::LegacyHands},
    {S::ArmAppearance,"ArmAppearance",T::Hands,"Arm visibility and game animations",L::Advanced,"Arm behavior",K::Choice,0,2,nullptr,"Game animation\0Follow controllers\0Hide both arms\0",P::Global,C::LegacyHands},
    {S::FreeArmAppearance,"FreeArmAppearance",T::Hands,"Arm visibility and game animations",L::Advanced,"Hide other arm",K::Toggle,0,1,nullptr,nullptr,P::Global,C::LegacyHands},
    {S::AnimationAllowed,"AnimationAllowed",T::Hands,"Arm visibility and game animations",L::Advanced,"Play weapon animations",K::Toggle,0,1,nullptr,nullptr,P::Profile,C::LegacyHands},
    {S::EquipAnimation,"EquipAnimation",T::Hands,"Arm visibility and game animations",L::Advanced,"Play equip animation",K::Toggle,0,1,nullptr,nullptr,P::Global,C::LegacyHands},
    {S::RenderLock,"RenderLock",T::Debug,"Legacy render lock",L::Debug,"Render lock",K::Choice,0,2,nullptr,"Off\0Absolute\0Difference\0",P::Global,C::LegacyHands},
    {S::RenderLateral,"RenderLateral",T::Debug,"Legacy render lock",L::Debug,"Lateral gain",K::Slider,0,2,"%.2f",nullptr,P::Global,C::LegacyHands},
    {S::RenderDepth,"RenderDepth",T::Debug,"Legacy render lock",L::Debug,"Depth gain",K::Slider,0,2,"%.2f",nullptr,P::Global,C::LegacyHands},
    {S::AimEnabled,"AimEnabled",T::Debug,"Aim implementation",L::Debug,"Controller aim",K::Toggle,0,1},
    {S::AimRuntimePose,"AimRuntimePose",T::Debug,"Aim implementation",L::Debug,"Use runtime aim pose",K::Toggle,0,1},
    {S::AimHandOrigin,"AimHandOrigin",T::Debug,"Aim implementation",L::Debug,"Ray starts at hand",K::Toggle,0,1},
    {S::LockOnDisabled,"LockOnDisabled",T::Debug,"Aim implementation",L::Debug,"Disable gamepad lock-on",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"To re-enable lock-on, save Debug defaults and restart. The original radius is not restored live."},
    {S::EyeSeparation,"EyeSeparation",T::Debug,"Projection calibration",L::Debug,"Rendered eye separation",K::Slider,45,80,"%.1f mm",nullptr,P::Global,C::Always,"Changes rendered eye offsets, not the physical headset IPD."},
    {S::InputEnabled,"InputEnabled",T::Debug,"Runtime switches",L::Debug,"VR controller input",K::Toggle,0,1},
    {S::CameraEnabled,"CameraEnabled",T::Debug,"Runtime switches",L::Debug,"VR camera",K::Toggle,0,1},
    {S::WalkProbe,"WalkProbe",T::Debug,"Movement diagnostics",L::Debug,"Log walk direction",K::Toggle,0,1},
    {S::MirrorWalk,"MirrorWalk",T::Debug,"Movement diagnostics",L::Debug,"Mirror movement direction",K::Toggle,0,1},
    {S::InstantWalk,"InstantWalk",T::Debug,"Movement diagnostics",L::Debug,"Instant movement direction",K::Toggle,0,1},
    {S::SceneDetection,"SceneDetection",T::Debug,"Scene detection",L::Debug,"Scripted scene detection",K::Toggle,0,1},
    {S::WorldFovGuard,"WorldFovGuard",T::Debug,"Scene detection",L::Debug,"Gameplay FOV guard",K::Toggle,0,1},
    {S::SceneHold,"SceneHold",T::Debug,"Scene detection",L::Debug,"Scene hold",K::Slider,0,10000,"%.0f ms",nullptr},
    {S::SubtitleInFrame,"SubtitleInFrame",T::Debug,"HUD routing",L::Debug,"Cutscene subtitles in frame",K::Toggle,0,1},
    {S::EffectsInFrame,"EffectsInFrame",T::Debug,"HUD routing",L::Debug,"Fullscreen effects in frame",K::Toggle,0,1},
    {S::EffectVertexLimit,"EffectVertexLimit",T::Debug,"HUD routing",L::Debug,"Effect vertex limit",K::Slider,0,256,"%.0f",nullptr},
    {S::EffectRtOnly,"EffectRtOnly",T::Debug,"HUD routing",L::Debug,"Use render-target discriminator",K::Toggle,0,1},
    {S::ScreenDistance,"ScreenDistance",T::HudMenus,"Flat screen for menus and loading",L::Advanced,"Distance",K::Slider,.5f,5,"%.2f m",nullptr},
    {S::CutsceneDisplay,"CutsceneDisplay",T::Comfort,"Cutscenes and special cameras",L::Advanced,"Cutscene display",K::Choice,0,1,nullptr,"Flat screen\0Immersive stereo\0",P::Global,C::Always,"Stereo is used where the game supplies a usable projection. Other special cameras still fall back to a flat screen."},
    {S::HideSceneArms,"HideSceneArms",T::Hands,"Arm visibility and game animations",L::Advanced,"Hide idle arms during scenes",K::Toggle,0,1,nullptr,nullptr,P::Global,C::LegacyHands},
    {S::GameSceneHands,"GameSceneHands",T::Hands,"Arm visibility and game animations",L::Advanced,"Game controls hands during scenes",K::Toggle,0,1,nullptr,nullptr,P::Global,C::LegacyHands},
    {S::PinPosition,"PinPosition",T::Hands,"Arm visibility and game animations",L::Advanced,"Keep hand position during animations",K::Toggle,0,1,nullptr,nullptr,P::Hand,C::LegacyHands},
    {S::PinRotation,"PinRotation",T::Hands,"Arm visibility and game animations",L::Advanced,"Keep hand rotation during animations",K::Toggle,0,1,nullptr,nullptr,P::Hand,C::LegacyHands},
    {S::HideHeldArm,"HideHeldArm",T::Hands,"Arm visibility and game animations",L::Advanced,"Hide held arm",K::Toggle,0,1,nullptr,nullptr,P::Global,C::LegacyHands},
    {S::BoneProbes,"BoneProbes",T::Debug,"Hand implementation",L::Debug,"Log hand and arm probes",K::Toggle,0,1},
    {S::HandsArmsSize,"HandAndArmSize",T::Hands,"Hand and weapon size",L::Basic,"Hands and arms size",K::Slider,.3f,2,"%.2fx",nullptr,P::Global,C::ComposedHands,"Both hands and both arms, always together, as drawn. 0.83 matches the Dishonored VR mod's hand."},
    {S::ShoulderBarForward,"ShouldersForward",T::Hands,"Arms",L::Basic,"Forward / backward",K::Slider,-60,60,"%+.1f cm",nullptr,P::Global,C::ComposedHands,"Moves both shoulders, measured from your eyes. They stay where you put them; an arm that cannot reach stretches first."},
    {S::ShoulderBarRight,"ShouldersRight",T::Hands,"Arms",L::Basic,"Right / left",K::Slider,-40,40,"%+.1f cm",nullptr,P::Global,C::ComposedHands,"Moves both shoulders, measured from your eyes. They stay where you put them; an arm that cannot reach stretches first."},
    {S::ShoulderBarUp,"ShouldersUp",T::Hands,"Arms",L::Basic,"Up / down",K::Slider,-80,30,"%+.1f cm",nullptr,P::Global,C::ComposedHands,"Moves both shoulders, measured from your eyes. They stay where you put them; an arm that cannot reach stretches first."},
    {S::ShoulderWidth,"ShouldersWidth",T::Hands,"Arms",L::Basic,"Shoulder width",K::Slider,10,90,"%.1f cm",nullptr,P::Global,C::ComposedHands,"Distance between the shoulders. An adult's is about 35-45 cm; 38.1 is the Dishonored fit."},
    {S::WeaponFollowsHands,"WeaponFollowsHands",T::Hands,"Hand and weapon size",L::Basic,"Weapon scales with the hands",K::Toggle,0,1,nullptr,nullptr,P::Global,C::ComposedHands,"The weapon follows the hands and arms size. Weapon size is then the weapon against the hand."},
    {S::HandPitch,"HandCalibTrimPitch",T::Hands,"Stored values (palm frame)",L::Advanced,"Tilt",K::Slider,-180,180,"%+.1f deg",nullptr,P::Hand,C::ComposedHands,"The stored rotation trim. The Move the hand rows edit this."},
    {S::HandYaw,"HandCalibTrimYaw",T::Hands,"Stored values (palm frame)",L::Advanced,"Turn",K::Slider,-180,180,"%+.1f deg",nullptr,P::Hand,C::ComposedHands,"The stored rotation trim. The Move the hand rows edit this."},
    {S::HandRoll,"HandCalibTrimRoll",T::Hands,"Stored values (palm frame)",L::Advanced,"Roll",K::Slider,-360,360,"%+.1f deg",nullptr,P::Hand,C::ComposedHands,"The stored rotation trim. The Move the hand rows edit this."},
    {S::HandGripForward,"HandFistTrimForward",T::Hands,"Stored values (palm frame)",L::Advanced,"Along the fingers",K::Slider,-30,30,"%+.1f cm",nullptr,P::Hand,C::ComposedHands,"Along the hand's own axes, so it moves the point the hand turns about."},
    {S::HandGripRight,"HandFistTrimRight",T::Hands,"Stored values (palm frame)",L::Advanced,"Across the palm",K::Slider,-30,30,"%+.1f cm",nullptr,P::Hand,C::ComposedHands,"Along the hand's own axes, so it moves the point the hand turns about."},
    {S::HandGripUp,"HandFistTrimUp",T::Hands,"Stored values (palm frame)",L::Advanced,"Out of the palm",K::Slider,-30,30,"%+.1f cm",nullptr,P::Hand,C::ComposedHands,"Along the hand's own axes, so it moves the point the hand turns about."},
    {S::UpperArmLength,"UpperArmLength",T::Hands,"Arms",L::Basic,"Upper arm length",K::Slider,.25f,2,"%.2fx",nullptr,P::Global,C::ComposedHands,"Both upper arms, as a share of the hands and arms size. 0.71 is the Dishonored fit on this model."},
    {S::ForearmLength,"ForearmLength",T::Hands,"Arms",L::Basic,"Forearm length",K::Slider,.25f,2,"%.2fx",nullptr,P::Global,C::ComposedHands,"Both forearms, as a share of the hands and arms size. 1.13 is the Dishonored fit on this model."},
    {S::ShowArms,"ShowArms",T::Hands,"Arms",L::Basic,"Show arms",K::Toggle,0,1,nullptr,nullptr,P::Global,C::ComposedHands,"Off: hands only."},
    {S::ShowControllers,"ShowControllers",T::Hands,"Move the hand (as you see it)",L::Basic,"Show the controllers",K::Toggle,0,1,nullptr,nullptr,P::Global,C::ComposedHands,"Your real controllers, half transparent, where you hold them. Hold still and move the hands onto them, then turn this off."},
    {S::Upscaler,"Upscaler",T::Graphics,"Upscaling and anti-aliasing (DLSS)",L::Basic,"Upscaling / anti-aliasing on",K::Choice,0,3,nullptr,"Off\0DLAA\0DLSS SR\0TAA\0",P::Global,C::Always,"NVIDIA RTX required. On starts DLAA at full resolution. The Mode below chooses how much smaller the game renders. Each choice applies live."},
    {S::DlssQuality,"DlssQuality",T::Graphics,"Upscaling and anti-aliasing (DLSS)",L::Basic,"Mode",K::Choice,0,4,nullptr,"Ultra Quality\0Quality\0Balanced\0Performance\0Ultra Performance\0",P::Global,C::Always,"The game resizes automatically; the Resolution section sets the output size."},
    {S::DlssModel,"DlssModel",T::Graphics,"Upscaling and anti-aliasing (DLSS)",L::Advanced,"Model",K::Choice,0,5,nullptr,"Transformer K\0Transformer J\0Transformer 2 M\0Fast CNN\0Transformer 2 L\0NVIDIA's pick per mode\0",P::Global,C::Always,"Fast CNN (the default) is the cheapest and best for frame rate, a little softer. Transformer 2 M is best for quality and costs the most with L. K can blur textures or make them seem to move in this game. The last choice takes K, M in Performance and L in Ultra Performance."},
    {S::DlssSharpen,"DlssSharpen",T::Graphics,"Upscaling and anti-aliasing (DLSS)",L::Basic,"Sharpening",K::Slider,0,1,"%.2f",nullptr,P::Global,C::Always,"Sharpens the finished DLSS or DLAA image. 0 turns it off. Lower it if fine edges shimmer."},
    {S::StereoMethod,"StereoMethod",T::Graphics,"Rendering method: Stereo or AFW",L::Basic,"Stereo method",K::Choice,0,2,nullptr,"Both eyes every frame\0Alternate eye (AER)\0Alternate frame warp (AFW)\0",P::Global,C::Always,"Both eyes every frame renders the scene twice per game frame (the default). Alternate eye renders one eye per game frame, like BioShock Remastered VR: the two frames of a pair share one camera and one moment of game time, and the headset shows each pair together. Alternate frame warp also renders one eye per frame, shows every frame, and rebuilds the other eye from both eyes' images and depth."},
    {S::AfwTint,"AfwTint",T::Graphics,"Rendering method: Stereo or AFW",L::Debug,"Tint the rebuilt eye by source",K::Toggle,0,1},
    {S::TemporalAudit,"TemporalAudit",T::Graphics,"Temporal diagnostics",L::Debug,"Log the motion-vector audit",K::Toggle,0,1},
    {S::PlasmidFxAlong,"PlasmidFxAlong",T::Weapons,"Plasmid effect",L::Basic,"Toward the fingers",K::Slider,-10,10,"%+.1f cm",nullptr,P::Global,C::ComposedHands,"Where the cast effect sits on your palm. Negative moves it back toward the wrist."},
    {S::PlasmidFxAcross,"PlasmidFxAcross",T::Weapons,"Plasmid effect",L::Basic,"Across the palm",K::Slider,-10,10,"%+.1f cm",nullptr,P::Global,C::ComposedHands,"Toward the index finger (+) or the little finger (-)."},
    {S::PlasmidFxOut,"PlasmidFxOut",T::Weapons,"Plasmid effect",L::Basic,"Out of the palm",K::Slider,-10,10,"%+.1f cm",nullptr,P::Global,C::ComposedHands,"Away from the palm surface (+) or into the hand (-)."},
    {S::PlasmidBeamDown,"PlasmidBeamDown",T::Weapons,"Plasmid effect",L::Basic,"Bolt aim down",K::Slider,-30,30,"%+.1f deg",nullptr,P::Global,C::ComposedHands,"Turns the Electro Bolt's beam down (+) or up (-) from your aim, for both hands. If the beam runs above the reticle, raise this until it meets it. The bolt's damage always follows the aim; this moves only the effect."},
    {S::AfwRebuild,"AfwRebuild",T::Graphics,"Rendering method: Stereo or AFW",L::Debug,"AFW: rebuild the other eye",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Off: the alternate frame warp still renders one eye per frame, but leaves the other eye to the headset's own reprojection. A crash test: if AFW only crashes with this on, the rebuild is involved."},
    {S::AfwHandGain,"AfwHandGain",T::Graphics,"Rendering method: Stereo or AFW",L::Debug,"AFW: hand depth gain",K::Slider,.25f,2,"%.2f",nullptr,P::Global,C::Always,"Corrects the depth of everything nearer than 80 cm (the hands and weapon) in the rebuilt eye. 1.00 = the stored depth as is (the default; the 0.65 the first captures measured was the arms drawn with the other eye's camera, fixed since). Set it to the hand-depth probe's hands number if it ever reads other than 1.00."},
    {S::AfwHandsMask,"AfwHandsMask",T::Graphics,"Rendering method: Stereo or AFW",L::Debug,"AFW: hands from the fresh eye",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The rebuilt eye takes the hands and weapon from the eye rendered this frame and drops its own old copy of them (they move with you, so carried forward as scenery they trail a frame behind and double while you move with the sticks). Off: the old behaviour, for comparison."},
    {S::AfwHandFollow,"AfwHandFollow",T::Graphics,"Rendering method: Stereo or AFW",L::Debug,"AFW: rebuilt hands follow the controllers",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Parts of a moving hand or weapon only the rebuilt eye can see move with your controller instead of staying where they were a frame ago."},
    {S::AfwStillShade,"AfwStillShade",T::Graphics,"Rendering method: Stereo or AFW",L::Debug,"AFW: still weapon keeps each eye's shine",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"While both controllers are still, the rebuilt eye keeps its own reflections on the weapon instead of the other eye's, which flicker."},
    {S::HandDepthProbe,"HandDepthProbe",T::Graphics,"Rendering method: Stereo or AFW",L::Debug,"Measure the hands' depth",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Needs Stereo method: both eyes every frame. Compares the two eyes' images of the hands with their depth and logs, every 5 s, the gain AFW needs."},
    {S::OutputWidth,"OutputWidth",T::Graphics,"",L::Basic,"Output width",K::Slider,0,8192,"%.0f",nullptr},
    {S::OutputHeight,"OutputHeight",T::Graphics,"",L::Basic,"Output height",K::Slider,0,8192,"%.0f",nullptr},
    {S::TemporalTaa,"TemporalTaa",T::Graphics,"Temporal diagnostics",L::Debug,"TAA (superseded anti-aliasing)",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Any GPU. Softer than DLAA; selecting it switches DLSS off."},
    {S::HandMotionVectors,"HandMotionVectors",T::Graphics,"Upscaling and anti-aliasing (DLSS)",L::Advanced,"Hand motion vectors",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Tells DLSS and TAA how each controller moved the hand and weapon, so their textures stay sharp while you move them instead of smearing. Off: the hands are treated as standing still in the room, for comparison."},
    {S::BarrelOrigin,"BarrelOrigin",T::Aim,"Aim origin and alignment",L::Basic,"Shots leave the barrel",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The bullet and the laser start at the drawn gun's muzzle, read from the weapon model itself, for every weapon. The origin sliders above are not used while it is on. Off: they start at the controller plus those sliders, as before."},
    {S::BarrelAim,"BarrelAim",T::Aim,"Aim origin and alignment",L::Basic,"Aim along the barrel",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The bullet and the laser point the way the drawn gun's barrel points, for every weapon, and turn with your wrist. The Tilt and Turn trims are not used while it is on. Off: the controller's aim plus those trims, as before."},
    {S::LaserInImage,"LaserInImage",T::Aim,"Aim laser",L::Advanced,"Draw the laser in the game image",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The laser and reticle are drawn into each eye's picture along the bullet's path, through the same camera as the gun, so the beam stays on the barrel. Walls and the gun cover them. Off: they float in the room, over everything and a frame behind."},
    {S::ReloadPlace,"ReloadPlace",T::Weapons,"Reload",L::Basic,"Reloads play",K::Choice,0,2,nullptr,"Off (hands stay on the controllers)\0At the gun\0In front of the face\0",P::Global,C::ComposedHands,"At the gun: the gun stays in your hand and the game's reload is played there, so your other hand comes to the gun wherever you hold it, does the reload and goes back to its controller. In front of the face: both hands leave the controllers for the flat game's reload. Off: only the gun's own parts move."},
    {S::ReloadGunMotion,"ReloadGunMotion",T::Weapons,"Reload",L::Advanced,"Gun moves with the reload",K::Slider,0,1,"%.2f",nullptr,P::Global,C::ComposedHands,"At the gun: how much of the reload's own movement of the gun (tilting it for the magazine) plays on top of your hand. 0 keeps the gun exactly where you hold it."},
    {S::ReloadJoin,"ReloadJoin",T::Weapons,"Reload",L::Advanced,"Other hand joins within",K::Slider,0,200,"%.0f cm",nullptr,P::Global,C::ComposedHands,"At the gun: your other hand joins the reload while the game's animation has it this close to the gun, and fades back to its controller over the next 20 cm. Larger: it always joins."},
    {S::GunRecoil,"GunRecoil",T::Weapons,"Recoil and haptics",L::Basic,"Recoil",K::Slider,0,1,"%.2f",nullptr,P::Global,C::ComposedHands,"How much of each gun's firing kick moves the gun in your hand. It kicks and settles back; the shot still goes where you were pointing. 0 keeps the gun still. Never the wrench."},
#define BVR_HUD_SPEC_ANCHOR(n, label, help) \
    {S::HudEl##n,"HudElement." #n,T::HudMenus,"HUD pieces",L::Basic,label,K::Choice,0,S::HudEl##n==S::HudElPrompt?5.0f:4.0f,nullptr,S::HudEl##n==S::HudElPrompt?kHudPromptAnchors:kHudAnchors,P::Global,C::Always,help},
    BVR_HUD_PIECES(BVR_HUD_SPEC_ANCHOR)
#undef BVR_HUD_SPEC_ANCHOR
    {S::HudHandWidth,"HudHandWidth",T::HudMenus,"HUD on the hands",L::Advanced,"Panel width",K::Slider,.08f,.6f,"%.2f m",nullptr,P::Global,C::Always,"The pieces on a hand travel as one panel, laid out as the game draws them, this wide. 0.22 is the Dishonored VR mod's tune."},
    {S::HudHandFace,"HudHandFace",T::HudMenus,"HUD on the hands",L::Advanced,"Panel faces",K::Choice,0,2,nullptr,"You\0Watch, back of the wrist\0Watch, inside of the wrist\0",P::Global,C::Always,"You: the panel floats above the hand and always turns to your eyes. As a watch: it lies on the wrist, turns with it, and shows only when you look at that side of the wrist."},
    {S::HudHandFollow,"HudHandFollow",T::HudMenus,"HUD on the hands",L::Advanced,"Watch follows",K::Choice,0,1,nullptr,"The forearm\0The hand\0",P::Global,C::Always,"The forearm: the watch stays still when you bend the wrist and turns only as the forearm turns, like a real watch. The hand: it moves with every turn of the hand."},
    {S::HudHandX,"HudHand.X",T::HudMenus,"HUD on the hands",L::Advanced,"Move left / right",K::Slider,-.3f,.3f,"%+.3f m",nullptr,P::Hand,C::Always,"In the panel's own frame, as you see it. Each hand keeps its own."},
    {S::HudHandY,"HudHand.Y",T::HudMenus,"HUD on the hands",L::Advanced,"Move up / down",K::Slider,-.3f,.3f,"%+.3f m",nullptr,P::Hand,C::Always,"In the panel's own frame, as you see it. Each hand keeps its own."},
    {S::HudHandZ,"HudHand.Z",T::HudMenus,"HUD on the hands",L::Advanced,"Move out / in",K::Slider,-.3f,.3f,"%+.3f m",nullptr,P::Hand,C::Always,"Toward you (out of the panel) or away. Each hand keeps its own."},
    {S::HudHandPitch,"HudHand.Pitch",T::HudMenus,"HUD on the hands",L::Advanced,"Tilt",K::Slider,-180,180,"%+.0f deg",nullptr,P::Hand,C::Always,"Turns the panel about its own left-right line. Each hand keeps its own."},
    {S::HudHandYaw,"HudHand.Yaw",T::HudMenus,"HUD on the hands",L::Advanced,"Turn",K::Slider,-180,180,"%+.0f deg",nullptr,P::Hand,C::Always,"Turns the panel about its own up-down line. Each hand keeps its own."},
    {S::HudHandRoll,"HudHand.Roll",T::HudMenus,"HUD on the hands",L::Advanced,"Roll",K::Slider,-180,180,"%+.0f deg",nullptr,P::Hand,C::Always,"Spins the panel about its own face. Each hand keeps its own."},
#define BVR_HUD_CHOICE(n, label, help) label "\0"
    {S::HudPiece,"HudPiece",T::HudMenus,"Adjust a piece",L::Advanced,"Piece",K::Choice,0,kHudPieceCount-1,nullptr,BVR_HUD_PIECES(BVR_HUD_CHOICE),P::Global,C::Always,"Choose a piece, then move it and size it below. On the HUD panel or in the world it moves from where the game draws it; on a hand, across and up the hand panel."},
#undef BVR_HUD_CHOICE
#define BVR_HUD_SPEC_PLACE(n, label, help) \
    {S::HudX##n,"HudPiece." #n ".X",T::HudMenus,"Adjust a piece",L::Advanced,"Left / right",K::Slider,-.6f,.6f,"%+.3f m",nullptr,P::Global,C::HudPiece}, \
    {S::HudY##n,"HudPiece." #n ".Y",T::HudMenus,"Adjust a piece",L::Advanced,"Up / down",K::Slider,-.6f,.6f,"%+.3f m",nullptr,P::Global,C::HudPiece}, \
    {S::HudScale##n,"HudPiece." #n ".Scale",T::HudMenus,"Adjust a piece",L::Advanced,"Size",K::Slider,.25f,3,"%.2fx",nullptr,P::Global,C::HudPiece},
    BVR_HUD_PIECES(BVR_HUD_SPEC_PLACE)
#undef BVR_HUD_SPEC_PLACE
    {S::HudScreenPause,"HudScreen.Pause",T::HudMenus,"Menus",L::Basic,"Pause menu",K::Choice,0,2,nullptr,kHudScreens,P::Global,C::Always,"In the world (the default) or on the HUD panel: the game keeps drawing in 3D behind the menu, and the menu stays where you were looking when it opened or sits where the HUD panel is. Flat screen: the anchored screen, with the world hidden."},
    {S::HudScreenMap,"HudScreen.Map",T::HudMenus,"Menus",L::Basic,"Map",K::Choice,0,2,nullptr,kHudScreens,P::Global,C::Always,"Where the map opens. The same choices as the pause menu."},
    {S::HudHideBackdrop,"HudScreen.HideBlur",T::HudMenus,"Menus",L::Basic,"Hide the blurred backdrop",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The paused game blurs the view behind its menus and the weapon and plasmid wheels. On: the blur is not drawn, and the world shows sharp behind the menu."},
    {S::HudScreenMachines,"HudScreen.Machines",T::HudMenus,"Menus",L::Basic,"Machines",K::Choice,0,2,nullptr,kHudScreens,P::Global,C::Always,"Vending machines, U-Invent, the Gatherer's Garden and the Gene Bank. The same choices as the pause menu. The hacking game always takes the flat screen: the game stops drawing the world for it."},
    {S::DialEnabled,"WheelDial",T::Weapons,"Weapon and plasmid dial",L::Basic,"Pick with your hand",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Open the weapon wheel with the right hand or the plasmid wheel with the left (see Open with grip + trigger), then move that hand toward the item and let go. The wheel is drawn where your hand was, centred on it. The sticks do nothing while the wheel is open. A quick squeeze still cycles. On the Steam Frame the bumpers open the wheels, and the grips only handle the weapon. Each item gets an equal share of the circle, however many you have."},
    {S::DialGripTrigger,"WheelDial.GripTrigger",T::Weapons,"Weapon and plasmid dial",L::Basic,"Open with grip + trigger",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"On: squeeze the grip and pull that hand's trigger to open its wheel (right: weapons, left: plasmids); keep the grip held to choose, let go to equip. The grip alone does nothing in the game, and while a grip is held its trigger does not fire. Off: the grip alone opens the wheel, as the game's bumper."},
    {S::DialHoldSwap,"WheelDial.HoldSwap",T::Weapons,"Weapon and plasmid dial",L::Basic,"Hold the hand swap until the wheel closes",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Opening the other hand's wheel makes the game swap hands and start the equip before the wheel shows, and the plasmid wheel equips each plasmid the stick lands on; with the game paused, the arm sits in that equip pose. On: the swap and the plasmid pick wait until you let go, so the arm keeps following your hand while you choose. Off: as the game does it."},
    {S::DialDirectionOnly,"WheelDial.DirectionOnly",T::Weapons,"Weapon and plasmid dial",L::Advanced,"Direction only",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Only the direction the hand moves counts, so a small movement picks. Off: the hand must travel the distance below."},
    {S::DialNeutral,"WheelDial.Neutral",T::Weapons,"Weapon and plasmid dial",L::Advanced,"Neutral radius",K::Slider,.5f,15,"%.1f mm",nullptr,P::Global,C::Always,"How far the hand moves before anything is picked."},
    {S::DialTravel,"WheelDial.Travel",T::Weapons,"Weapon and plasmid dial",L::Advanced,"Hand travel (direction only off)",K::Slider,2,30,"%.0f cm",nullptr,P::Global,C::Always,"With Direction only off and Equal shares off: the movement for a full stick."},
    {S::DialSnap,"WheelDial.Snap",T::Weapons,"Weapon and plasmid dial",L::Advanced,"Equal shares",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Each item you have gets an equal slice of the circle and empty slots cannot be picked. Off: the game's own wedges, where the corners are narrower."},
    {S::DialEntryTilt,"WheelDial.EntryTilt",T::Weapons,"Weapon and plasmid dial",L::Advanced,"Follow head tilt on opening",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The dial's plane tilts with your head when it opens. Off: upright."},
    {S::DialEntryYaw,"WheelDial.EntryYaw",T::Weapons,"Weapon and plasmid dial",L::Advanced,"Follow head direction on opening",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The dial's plane turns to where you look when it opens. Off: it faces your position from the hand."},
    {S::DialWidth,"WheelDial.Width",T::Weapons,"Weapon and plasmid dial",L::Basic,"Wheel size at the hand",K::Slider,.15f,1.2f,"%.2f m",nullptr,P::Global,C::Always,"The width of the wheel where the grip was pressed. 0.5 makes the ring itself about 0.35 m, the Dishonored VR mod's tune."},
    {S::DialDistance,"WheelDial.Distance",T::Weapons,"Weapon and plasmid dial",L::Advanced,"Wheel distance offset",K::Slider,-.3f,.5f,"%+.2f m",nullptr,P::Global,C::Always,"Moves the drawn wheel along its facing (+ farther from you). Where the hand starts stays the same, so you never reach for the wheel."},
    {S::GrabEnabled,"Grab.HandOver",T::Controls,"Grab and hand-over",L::Basic,"Grab with the grip",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Squeeze a grip with that hand close to your other hand to grab instead of opening a wheel. Grabbing with the hand that has no gun takes the gun into that hand: its trigger fires and the aim follows it. Away from your other hand, the grip opens the wheel as before."},
    {S::GrabDistance,"Grab.Distance",T::Controls,"Grab and hand-over",L::Advanced,"Grab distance",K::Slider,5,40,"%.0f cm",nullptr,P::Global,C::Always,"How close your hands must be to grab (BioShock Remastered VR's two-handed grab: 12 cm). Once holding, the grab stays until you let go of the grip; the hand without the gun buzzes while it is close enough."},
    {S::GrabMirror,"Grab.MirrorHands",T::Controls,"Grab and hand-over",L::Basic,"Mirror the hands with the gun in the left hand",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The game only has a right hand holding the gun. On: with the gun in your left hand, each hand takes the other's pose mirrored - your left hand holds the gun the way the right one did, your right hand does what the left did. Off: the game's right hand is drawn on your left controller."},
    {S::GrabMirrorGun,"Grab.MirrorFlamethrower",T::Controls,"Grab and hand-over",L::Basic,"Mirror the flamethrower too",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The flamethrower's handle is on one side of its tank. On: in your left hand it is drawn as the mirror image of the right-hand hold, the handle on the other side, in your hand. Off: the same gun turned to your left hand, the handle away from it."},
    {S::TwoHandEnabled,"TwoHand.Grip",T::Weapons,"Two-handed grip",L::Basic,"Hold two-handed guns with both hands",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The Tommy Gun, the shotgun, the grenade launcher, the chemical thrower and the crossbow: bring your other hand to where the game holds the gun with its second hand - it buzzes when you are close - and squeeze its grip. That hand stays on the gun and the gun points along both hands. Let go of the grip to let go. That grip never opens the plasmid wheel while it is on the gun."},
    {S::TwoHandDistance,"TwoHand.Distance",T::Weapons,"Two-handed grip",L::Advanced,"Two-handed grab distance",K::Slider,5,30,"%.0f cm",nullptr,P::Global,C::Always,"How close your hand must be to where the game holds the gun with its second hand (BioShock Remastered VR: 12 cm). Holding, the hand lets go if it slides 8 cm further than this along the gun."},
    {S::TwoHandOffFwd,"TwoHand.OffForward",T::Weapons,"Two-handed grip",L::Basic,"Other hand: forward / back",K::Slider,-20,20,"%+.1f cm",nullptr,P::Profile,C::ComposedHands,"Moves where your other hand holds this two-handed gun, along the gun. The place it grabs moves with it. Saved for each weapon."},
    {S::TwoHandOffRight,"TwoHand.OffRight",T::Weapons,"Two-handed grip",L::Basic,"Other hand: right / left",K::Slider,-20,20,"%+.1f cm",nullptr,P::Profile,C::ComposedHands,"Moves where your other hand holds this two-handed gun, across the gun (mirrored with the gun in your left hand). Saved for each weapon."},
    {S::TwoHandOffUp,"TwoHand.OffUp",T::Weapons,"Two-handed grip",L::Basic,"Other hand: up / down",K::Slider,-20,20,"%+.1f cm",nullptr,P::Profile,C::ComposedHands,"Moves where your other hand holds this two-handed gun, up or down on the gun. Saved for each weapon."},
    {S::ShotHaptics,"Haptics.Shots",T::Weapons,"Recoil and haptics",L::Basic,"Feel the shots",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"A kick in the hand holding the gun on every shot, read off the game's own firing animation (as BioShock Remastered VR does), so it follows the fire rate and never kicks on an empty click. With two hands on the gun the other hand feels it too."},
    {S::ShotHapticStrength,"Haptics.ShotStrength",T::Weapons,"Recoil and haptics",L::Advanced,"Shot kick strength",K::Slider,0,1,"%.2f",nullptr,P::Global,C::Always,"How hard each shot kicks (1 = full)."},
    {S::ReachBuzzStyle,"Haptics.Reach",T::Weapons,"Recoil and haptics",L::Basic,"Grab cue",K::Choice,0,1,nullptr,"Tap\0Continuous\0",P::Global,C::Always,"What your hand feels when it can grab: the gun from your other hand, the two-handed grip, or a part of a reload such as a new magazine at your waist. Tap: one short knock as the hand gets there. Continuous: it buzzes as long as the hand stays."},
    {S::ManualReload,"Reload.Manual",T::Weapons,"Reload",L::Basic,"Reload with your hands",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Reload the pistol, the Tommy Gun and the shotgun by hand, the game's own reload following your hands. Tommy Gun: grab the drum with your other hand and pull it down, let go, take a new drum from your waist and push it up into place, then pull the bolt back. Pistol: push the barrel down to break it open, pull the cylinder out, let go, take a new one from your waist and put it in, then flick the gun up (or push the barrel back up) to close it. Shotgun: take a shell from your waist and press it into the loading port, once per shell, then pump. Your hand buzzes where it should grab. Pistol and Tommy Gun: the reload button opens the gun and drops the empty cylinder or drum - take a new one from your waist. Off: the reload button reloads the usual way."},
    {S::ReloadAbort,"Reload.Abort",T::Weapons,"Reload",L::Basic,"End a reload early",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Shotgun: a pump stroke while you are loading shells ends the reload with the shells already in and cocks the gun. Pistol: the reload button while the gun waits for a new cylinder puts the gun away and brings it back closed with the rounds it had. Both go through the game's own interrupt, as a weapon switch does. If the hands ever stay down after one, turn this off."},
    {S::RoomSnapshot,"RoomSnapshot",T::HudMenus,"Flat screen for menus and loading",L::Basic,"Room around the screen",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"While a level loads or a menu is up, the last room you stood in surrounds the flat screen instead of black. The picture builds as you look around in the game, so a room you only glanced at shows gaps."},
    {S::RoomCapture,"RoomCapture",T::HudMenus,"Flat screen for menus and loading",L::Basic,"Capture this room now",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Takes about ten seconds: your hands and gun are hidden, the view sweeps the whole room while you watch it fill in, and the result is kept for this level and shown around every loading screen and menu here from then on. Stand where you want the room taken from, then turn this on."},
    {S::RoomCircle,"RoomCircle",T::HudMenus,"Flat screen for menus and loading",L::Basic,"Loading board circle",K::Slider,0,1.0f,"%.2f",nullptr,P::Global,C::Always,"Cuts the loading board to a circle of this radius (in fractions of the screen's height) when the room is behind it. 0 keeps the whole board."},
    {S::AnimShots,"AnimShots",T::Debug,"Animation snapshots",L::Basic,"Keep pictures of animations",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"For telling the developer what you saw: while on, every reload, lever, shot, grab and two-handed hold is kept as a few pictures of what the headset showed (the newest 20 only, in the dumps folder). Say when something looked wrong and the pictures of that moment show it."},
    {S::ReticleDynamic,"ReticleDynamic",T::Aim,"Reticle",L::Debug,"Reticle on what you aim at",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Reticle,"The reticle sits on the surface your aim points at, near or far, so both eyes meet on it, as in The Darkness II VR and BO3 Zombies VR. With nothing within 60 m it sits at 60 m. Off: at the reticle distance above. The engine finds the surface; with AFW, DLSS or TAA on, the picture's depth does."},
    {S::PlasmidSharedAim,"PlasmidSharedAim",T::Aim,"Reticle",L::Basic,"One aim for all plasmids",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Every plasmid uses the same aim, so adjusting the reticle with one plasmid moves it for all of them. It starts from the plasmid you hold when you first use it. Off: each plasmid keeps its own aim."},
    {S::DualPlasmids,"DualPlasmids",T::Weapons,"Dual plasmids",L::Basic,"Cast plasmids from both hands",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"With a plasmid in hand, each trigger casts it from its own hand: the left trigger from your left hand, the right trigger from your right, both together from both. The right hand aims with the plasmid aim mirrored and gets its own reticle. Off: the right trigger switches to your weapon as usual."},
    {S::RightPlasmid,"RightPlasmid",T::Weapons,"Dual plasmids",L::Basic,"Right hand's plasmid",K::Choice,0,11,nullptr,"Same as the left\0Incinerate!\0Electro Bolt\0Winter Blast\0Telekinesis\0Sonic Boom\0Insect Swarm\0Enrage\0Security Bullseye\0Target Dummy\0Cyclone Trap\0Hypnotize Big Daddy\0",P::Global,C::Always,"With dual plasmids on, the right hand can hold a different plasmid from the left: each hand casts its own, with its own effects and EVE use. It takes the highest level of that plasmid you own; one you do not own yet leaves the right hand on the left's plasmid. Telekinesis in both hands holds two objects at once."},
    {S::CastHandOnly,"CastHandOnly",T::Weapons,"Dual plasmids",L::Basic,"Only the casting hand animates",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The game's plasmid cast moves both hands. On: only the hand that casts plays it; the other hand keeps its pose. With dual plasmids each hand is already its own."},
    {S::RightHandOwnLook,"RightHandOwnLook",T::Weapons,"Dual plasmids",L::Basic,"Right hand shows its own plasmid",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"With a different plasmid in each hand, the right hand is drawn by its own plasmid's hands, so it looks like that plasmid (ice, fire, electricity) instead of copying the left hand. Off: the right hand copies the left hand's look."},
    {S::GunPlasmid,"GunPlasmid",T::Weapons,"Gun + plasmid",L::Basic,"Plasmid in the left hand with a gun out",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"With a gun in hand, the left trigger casts your last plasmid from your left hand and the gun stays in your right; the right trigger still fires the gun. Off: the left trigger puts the gun away and switches to the plasmids, as the game does."},
    {S::ReticleSizeL,"ReticleSizeL",T::Aim,"Reticle",L::Basic,"Reticle size (left hand)",K::Slider,.1f,3,"%.2f deg",nullptr,P::Global,C::Reticle},
    {S::ReticleColorL,"ReticleColorL",T::Aim,"Aim color",L::Basic,"Color (left hand)",K::Choice,0,7,nullptr,"White\0Red\0Green\0Blue\0Yellow\0Light blue\0Pink\0Orange\0",P::Global,C::Always,"The colour of the reticle or laser of whatever your left hand holds (a plasmid, or a gun handed to it), so with a gun and a plasmid out you can tell the two apart."},
    {S::ReticleColorR,"ReticleColorR",T::Aim,"Aim color",L::Basic,"Color (right hand)",K::Choice,0,7,nullptr,"White\0Red\0Green\0Blue\0Yellow\0Light blue\0Pink\0Orange\0",P::Global,C::Always,"The colour of the reticle or laser of whatever your right hand holds."},
    {S::LaserColorL,"LaserColorL",T::Aim,"Aim color",L::Advanced,"Laser color (left hand)",K::Choice,0,7,nullptr,"White\0Red\0Green\0Blue\0Yellow\0Light blue\0Pink\0Orange\0",P::Global,C::Always,"The colour of the laser of whatever your left hand holds, whatever the reticle's colour. With a gun and a plasmid out each hand has its own laser."},
    {S::LaserColorR,"LaserColorR",T::Aim,"Aim color",L::Advanced,"Laser color (right hand)",K::Choice,0,7,nullptr,"White\0Red\0Green\0Blue\0Yellow\0Light blue\0Pink\0Orange\0",P::Global,C::Always,"The colour of the laser of whatever your right hand holds, whatever the reticle's colour."},
    {S::PalmAim,"PalmAim",T::Weapons,"Gun + plasmid",L::Basic,"Cast from the palm",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"With a gun and a plasmid out, the plasmid leaves your left palm and flies the way the palm faces. Off: it aims along the controller, like a pistol."},
    {S::PalmAimTilt,"PalmAimTilt",T::Weapons,"Gun + plasmid",L::Basic,"Palm aim tilt",K::Slider,-45,45,"%.0f deg",nullptr,P::Global,C::Always,"Turns the palm's aim about your hand, if the plasmid flies a little above or below where your palm faces."},
    {S::TouchA,"TouchA",T::Controls,"Buttons",L::Basic,"A button does",K::Choice,0,6,nullptr,"None\0Use / interact\0First aid\0Reload / hack / EVE\0Jump\0Crouch\0Zoom\0",P::Global,C::Always,"What the A button (right controller) does in the game. The game's own prompts then show your button."},
    {S::TouchB,"TouchB",T::Controls,"Buttons",L::Basic,"B button does",K::Choice,0,6,nullptr,"None\0Use / interact\0First aid\0Reload / hack / EVE\0Jump\0Crouch\0Zoom\0",P::Global,C::Always,"What the B button (right controller) does in the game."},
    {S::TouchX,"TouchX",T::Controls,"Buttons",L::Basic,"X button does",K::Choice,0,6,nullptr,"None\0Use / interact\0First aid\0Reload / hack / EVE\0Jump\0Crouch\0Zoom\0",P::Global,C::Always,"What the X button (left controller) does in the game."},
    {S::TouchY,"TouchY",T::Controls,"Buttons",L::Basic,"Y button does",K::Choice,0,6,nullptr,"None\0Use / interact\0First aid\0Reload / hack / EVE\0Jump\0Crouch\0Zoom\0",P::Global,C::Always,"What the Y button (left controller) does in the game."},
    {S::TouchStickClickL,"TouchStickClickL",T::Controls,"Buttons",L::Basic,"Left stick click does",K::Choice,0,6,nullptr,"None\0Use / interact\0First aid\0Reload / hack / EVE\0Jump\0Crouch\0Zoom\0",P::Global,C::Always,"What clicking the left stick does in the game."},
    {S::ButtonPrompts,"ButtonPrompts",T::Controls,"Buttons",L::Basic,"Show your buttons",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The game's button icons - menus, prompts, the HUD - show your controllers' buttons (as set above) instead of the Xbox controller's. A change here, or to a button above, shows from the next launch."},
    {S::ScreenKeyDark,"ScreenKeyDark",T::HudMenus,"Flat screen for menus and loading",L::Basic,"See the room through dark parts",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"With the room behind a menu or loading screen, the screen's dark areas turn see-through. Off: the screen is solid; only the room around it shows."},
    {S::ScreenCorner,"ScreenCorner",T::HudMenus,"Flat screen for menus and loading",L::Basic,"Screen corner rounding",K::Slider,0,0.25f,"%.2f",nullptr,P::Global,C::Always,"How round the screen's corners are when it is not cut to a circle (Loading board circle at 0). 0 keeps square corners."},
    {S::UiAspect,"UiAspect",T::HudMenus,"Flat screen for menus and loading",L::Basic,"UI in its 4:3 shape",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The HUD panel, the flat screen and the menu backdrop are shown 4:3, the shape the game draws them for. Off: they take the frame's own, narrower shape, as before (HUD pieces you placed move back)."},
    {S::ButtonIconStyle,"ButtonIconStyle",T::Controls,"Buttons",L::Basic,"Button icon style",K::Choice,0,1,nullptr,"Simple\0Stylized\0",P::Global,C::Always,"How your buttons look in the game's prompts: Simple flat icons, or Stylized brass and steel. Shows from the next launch."},
    {S::HandsDepth,"Hands.Depth",T::Hands,"Hands in the world",L::Basic,"Hands go behind walls",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Your hands and weapon are hidden by walls and objects in front of them, like everything else. Off: the game's way, drawn over everything. With DLSS on, the hands lose their own motion vectors while this is on."},
    {S::HandsSolid,"Hands.Solid",T::Hands,"Hands in the world",L::Basic,"Hands stop at walls",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Your fist and the weapon you hold stop at walls, floors and doors instead of passing through: the drawn hand, its aim and its laser stay at the surface while the controller goes on. Off: they pass through."},
    {S::WeaponReach,"Hands.WeaponReach",T::Hands,"Hands in the world",L::Basic,"Weapon reach",K::Slider,-10,20,"%+.0f",nullptr,P::Global,C::Always,"Where a gun stops against a wall, about centimetres past its muzzle: raise it if guns stop short of the wall, lower it if the barrel goes into the wall. Every gun at once; the wrench has its own fixed length."},
    {S::HeadInWalls,"Hands.HeadInWalls",T::Hands,"Hands in the world",L::Basic,"Head in walls",K::Choice,0,2,nullptr,"Fade\0Stop\0Off\0",P::Global,C::Always,"Leaning into a wall or a floor. Fade: the view quickly fades to dark before your eyes reach the surface, and comes back as you lean out. Stop: the view stops at the surface while the head goes on, which some find uncomfortable. Off: you see through."},
    {S::HandsPush,"Hands.Push",T::Hands,"Hands in the world",L::Basic,"Push objects",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Loose objects (bottles, boxes, bodies) are knocked away when a hand swings into them, with a buzz. A hand going into a wall buzzes once."},
    {S::HandsPushStrength,"Hands.PushStrength",T::Hands,"Hands in the world",L::Basic,"Push strength",K::Slider,0.25f,3,"%.2fx",nullptr,P::Global,C::Always,"How hard a hit throws an object: 1 gives it your hand's speed."},
    {S::WholeGun,"Hands.WholeGun",T::Hands,"Hands in the world",L::Basic,"Whole gun collides",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"On: the whole gun stops at walls - its stock, magazine and sides as well as its barrel. Off: only a line from the hand to the muzzle does. The wrench is always a line."},
    {S::ItemResize,"ItemResize",T::Hands,"Hand and weapon size",L::Basic,"Resize pickups",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"On: the pickups in the world take the size below. Weapons become no longer than the ones in your hand. The size is kept in your saves. Off: the mod writes no sizes at all, and the pickups around you go back to the game's own size."},
    {S::ItemSize,"ItemSize",T::Hands,"Hand and weapon size",L::Basic,"Pickup size",K::Slider,.3f,1.5f,"%.2fx",nullptr,P::Global,C::Always,"The size of what you pick up: money, audio diaries, ammo, food, weapons. It also follows Hands and arms size."},
    {S::AimStyle,"AimStyleL",T::Aim,"Aim style",L::Basic,"Aim with (left hand)",K::Choice,0,4,nullptr,"Reticle\0Laser beam\0Laser beam + reticle\0Laser dots\0Nothing\0",P::Global,C::Always,"Reticle: a dot where your aim meets what it points at. Laser beam: a continuous laser that stops where it hits. Laser dots: a dotted laser to what you aim at. The wrench and the camera show nothing. The engine finds the hit; with DLSS, DLAA or AFW on, the picture's depth does."},
    {S::AimStyleR,"AimStyleR",T::Aim,"Aim style",L::Basic,"Aim with (right hand)",K::Choice,0,4,nullptr,"Reticle\0Laser beam\0Laser beam + reticle\0Laser dots\0Nothing\0",P::Global,C::Always,"Reticle: a dot where your aim meets what it points at. Laser beam: a continuous laser that stops where it hits. Laser dots: a dotted laser to what you aim at. The wrench and the camera show nothing. The engine finds the hit; with DLSS, DLAA or AFW on, the picture's depth does."},
    {S::CamForward,"Camera.Forward",T::Hands,"Research camera",L::Basic,"Camera across the palm",K::Slider,-30,30,"%.1f",nullptr,P::Global,C::Always,"Moves the camera in the hand along the grip socket's first axis (game units, about 1 cm each). Mirrored in the left hand."},
    {S::CamRight,"Camera.Right",T::Hands,"Research camera",L::Basic,"Camera out of the palm",K::Slider,-30,30,"%.1f",nullptr,P::Global,C::Always,"Moves the camera along the grip socket's second axis: into or out of the palm."},
    {S::CamUp,"Camera.Up",T::Hands,"Research camera",L::Basic,"Camera along the fingers",K::Slider,-30,30,"%.1f",nullptr,P::Global,C::Always,"Moves the camera along the grip socket's third axis."},
    {S::CamPitch,"Camera.Pitch",T::Hands,"Research camera",L::Basic,"Camera turn 1",K::Slider,-180,180,"%.0f deg",nullptr,P::Global,C::Always,"Turns the camera about the grip socket's first axis."},
    {S::CamYaw,"Camera.Yaw",T::Hands,"Research camera",L::Basic,"Camera turn 2",K::Slider,-180,180,"%.0f deg",nullptr,P::Global,C::Always,"Turns the camera about the grip socket's second axis."},
    {S::CamRoll,"Camera.Roll",T::Hands,"Research camera",L::Basic,"Camera turn 3",K::Slider,-180,180,"%.0f deg",nullptr,P::Global,C::Always,"Turns the camera about the grip socket's third axis."},
    {S::CamSize,"Camera.Size",T::Hands,"Research camera",L::Basic,"Camera size",K::Slider,.1f,1.5f,"%.2fx",nullptr,P::Global,C::Always,"The camera model's size against the game's world pickup."},
    {S::CamScreenRight,"Camera.BackScreenAcross",T::Hands,"Research camera",L::Basic,"Screen across",K::Slider,-20,20,"%.1f",nullptr,P::Global,C::Always,"The screen on the camera's back: moves it across the back (the model's units, before its size)."},
    {S::CamScreenUp,"Camera.BackScreenUp",T::Hands,"Research camera",L::Basic,"Screen up",K::Slider,-20,20,"%.1f",nullptr,P::Global,C::Always,"Moves the screen up or down the camera's back."},
    {S::CamScreenBack,"Camera.BackScreenOut",T::Hands,"Research camera",L::Basic,"Screen out",K::Slider,-5,10,"%.1f",nullptr,P::Global,C::Always,"Moves the screen out from the camera's back, toward you, or into it."},
    {S::CamScreenSize,"Camera.BackScreenSize",T::Hands,"Research camera",L::Basic,"Screen size",K::Slider,5,40,"%.1f",nullptr,P::Global,C::Always,"The screen's side, in the model's units."},
    {S::CamAimPitch,"Camera.AimPitch",T::Hands,"Research camera",L::Basic,"Screen and photo tilt",K::Slider,-180,180,"%.0f deg",nullptr,P::Global,C::Always,"Tilts the screen and the direction the photo is taken in, up or down against the controller. Hold the camera up like a real one and tilt until the screen faces you and the cone points where the lens does."},
    {S::CamAimYaw,"Camera.AimYaw",T::Hands,"Research camera",L::Basic,"Screen and photo turn",K::Slider,-180,180,"%.0f deg",nullptr,P::Global,C::Always,"Turns the screen and the photo direction left or right. Mirrored in the left hand."},
    {S::CamAimRoll,"Camera.AimRoll",T::Hands,"Research camera",L::Basic,"Screen and photo roll",K::Slider,-180,180,"%.0f deg",nullptr,P::Global,C::Always,"Rolls the screen and the photo about the pointing direction. Mirrored in the left hand."},
    {S::CamScreen,"Camera.Screen",T::Hands,"Research camera",L::Basic,"Screen on the camera",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"On: a screen on the camera's back shows what the photo will take, and the shutter flashes on it. Off: no screen; the game's shutter shows on the HUD."},
    {S::HudScreenOther,"HudScreen.Other",T::HudMenus,"Menus",L::Basic,"Tutorials and messages",K::Choice,0,2,nullptr,kHudScreens,P::Global,C::Always,"The game's other paused screens: tutorials, messages, the new research level. The same choices as the pause menu."},
    {S::CamScreenShape,"Camera.ScreenShape",T::Hands,"Research camera",L::Basic,"Screen shape",K::Choice,0,1,nullptr,"Round\0Square\0",P::Global,C::Always,"The screen on the camera's back: round or square, with a frame of the same shape."},
    {S::RecenterMode,"RecenterMode",T::Comfort,"Viewpoint",L::Basic,"Recenter mode",K::Choice,0,1,nullptr,"Seated\0Standing\0",P::Global,C::Always,"Seated: Recenter puts your eyes at the game's eye height from wherever your head is. Standing: Recenter only turns and moves you level, and keeps the height it set first, so ducking or kneeling in the room lowers your view. After choosing Standing, stand up and press Recenter once to set your height."},
    {S::MenuScene,"MenuScene",T::System,"Main menu",L::Basic,"Live lighthouse behind the main menu",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The main menu stands in the real lighthouse level, in stereo, instead of over its flat movie. On at the main menu, the level loads at once; off, the stock menu is back the next time the main menu comes up. The level stays loaded while the menu is up, so the first level after it needs more memory: with an HD texture pack that can run the 32-bit game out of memory, and the load crashes."},
    {S::MenuOnlineOff,"MenuOnlineOff",T::System,"Main menu",L::Basic,"Turn off 2K services",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"The game does not connect to 2K: no connecting message, no news and no account status in the main menu. Off: all of them are there as in the original. A change shows the next time the game starts."},
    {S::MenuHands,"HudScreen.Hands",T::HudMenus,"Menus",L::Basic,"Hands or controllers",K::Choice,0,1,nullptr,"Hands\0Controllers\0",P::Global,C::Always,"What you point with in the pause menu, the map and the machines while the game stays in 3D behind them. Hands: the game's hands, with the pointer from the gun or the hand. Controllers: your controllers, with the hands and the weapon hidden. Neither shows an aim laser there. Where the game draws no hands, as in the main menu or on the flat screen, the controllers show."},
    {S::GazePickup,"GazePickup",T::Controls,"Eye tracking",L::Basic,"Look at things to use them",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"On: a pickup, a door or a machine is chosen by looking at it with your eyes; your head need not turn to it. The choice stays while your eyes rest on it. Needs a headset that tracks your eyes and shares it, as the Steam Frame does through SteamVR. Without that, and while your eyes are not seen, your head chooses as in the original. Off: always your head."},
    {S::HandSteady,"HandSteady",T::Hands,"Steadiness",L::Basic,"Steady your hands",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"Smooths hand tremor out of the hands, the weapon, the aim and the menu pointer. A still hand is steadied most; a fast move is barely delayed."},
    {S::HandSteadyStrength,"HandSteadyStrength",T::Hands,"Steadiness",L::Basic,"Steadiness strength",K::Slider,0,1,"%.2f",nullptr,P::Global,C::HandSteady,"Higher is steadier and follows your hand a little later."},
    {S::PauseMenu,"VrPauseMenu",T::HudMenus,"Menus",L::Basic,"VR pause menu",K::Toggle,0,1,nullptr,nullptr,P::Global,C::Always,"On: the Menu button opens the mod's own pause menu on the VR panel: Resume, Save, Load, VR settings and Quit, worked with the pointer. Game options and map in it opens the game's own pause menu. Off: the Menu button opens the game's pause menu as in the original."},
};
static_assert(std::size(kSpecs) == static_cast<std::size_t>(S::Count));
// spec(id) indexes this table by the enum value, so a row out of the enum's order makes
// F10 show one setting and change another (2026-10-16: Equal shares toggled grip +
// trigger). Every row must sit at its own id.
constexpr bool rows_in_enum_order() {
    for (std::size_t i = 0; i < std::size(kSpecs); ++i)
        if (static_cast<std::size_t>(kSpecs[i].id) != i) return false;
    return true;
}
static_assert(rows_in_enum_order(), "kSpecs rows must be in Setting enum order");
}
const Spec* specs(std::size_t& count) { count = std::size(kSpecs); return kSpecs; }
const Spec& spec(Setting id) {
    const auto index = static_cast<std::size_t>(id);
    assert(index < std::size(kSpecs) && kSpecs[index].id == id);
    return kSpecs[index];
}
const char* tab_name(Tab tab) {
    const char* names[] = {"Controls","Comfort","Hands","Weapons & Plasmids","Aim","HUD & Menus","Graphics","System","Debug"};
    return names[static_cast<int>(tab)];
}
bool is_player_setting(Setting id) { return spec(id).level != Level::Debug; }
bool valid_value(const Spec& s, float value) {
    return std::isfinite(value) && value >= s.min && value <= s.max &&
        (s.kind == Kind::Slider || value == std::floor(value));
}
bool visible(const Spec& s, Level level, const Context& c) {
    if (s.level > level) return false;
    // 2026-12-15: the reticle and laser switches live on as saved preferences; Aim style (AimStyle) sets them.
    if (s.id == Setting::Reticle || s.id == Setting::Laser) return false;
    switch(s.condition) {
        case Condition::ComposedHands: return c.handMode>=4;
        case Condition::LegacyHands: return c.handMode < 4;
        case Condition::LegacySolver: return c.handMode < 4 && !c.solverV2;
        case Condition::SolverChoice: return c.handMode < 4 && c.hasSolverChoice;
        case Condition::HandPoseChoice: return c.handMode < 3;
        case Condition::HudPiece:
            return (static_cast<int>(s.id) - static_cast<int>(Setting::HudXHealth)) / 3 == c.hudPiece;
        default: return true;
    }
}
const char* disabled_reason(const Spec& s, const Backend& b, int hand) {
    const auto c = b.context();
    if(!c.engineReady && s.id!=S::TextSize && s.id!=S::ViewLevel)
        return "Waiting for the game's camera hook.";
    if (s.scope == Scope::Profile && (hand < 0 || c.profile.empty() || c.profileHand != hand))
        return "Equip an item in the selected hand to edit its profile.";
    switch(s.condition) {
        case Condition::Swing: if(!b.read(S::Swing,0)) return "Enable Swing to attack to adjust this."; break;
        case Condition::Reticle: if(!b.read(S::Reticle,0)) return "Enable the reticle to adjust this."; break;
        case Condition::Laser: if(!b.read(S::Laser,0)) return "Enable the aim laser to adjust this."; break;
        case Condition::BodyFollow: if(!b.read(S::BodyFollow,0)) return "Enable Walk toward your view to adjust this."; break;
        case Condition::HandSteady: if(!b.read(S::HandSteady,0)) return "Enable Steady your hands to adjust this."; break;
        case Condition::Vignette: if(!b.read(S::Vignette,0)) return "Enable Narrow the view while moving to adjust this."; break;
        case Condition::CustomFov: if(!b.read(S::CustomFov,0)) return "Enable custom gameplay FOV to adjust this."; break;
        case Condition::R3Free: if(b.read(S::AmmoModifier,0)==2) return "Right-stick click is assigned to ammo selection."; break;
        case Condition::GameOwnsView: if(b.read(S::CineDrive,0)==0) return "The headset currently owns the view."; break;
        case Condition::SkeletalWeapon: if(c.profile.empty() || c.profileHand != 1 || c.profile=="Wrench") return "Equip a skeletal weapon to adjust its size."; break;
        default: break;
    }
    if(s.id==S::EyeSeparation && c.headsetEyes) return "Taken from your headset. Turn its own dial to change it.";
    if(s.id==S::SceneTurnRate && !b.read(S::SceneTurning,0)) return "Enable turning during cutscenes to adjust this.";
    if((s.id==S::FreeArmAppearance || s.id==S::HideHeldArm) && b.read(S::ArmAppearance,0)==2) return "Arm behavior is set to hide both arms.";
    if((s.id==S::HudDistance || s.id==S::HudWidth || s.id==S::HudHeight) && !b.read(S::HudPanel,0)) return "Enable the HUD panel to adjust its placement.";
    if(s.id>=S::HudElHealth && s.id<=S::HudScreenMachines && !b.read(S::HudPanel,0)) return "Enable the HUD panel to place its pieces.";
    if(s.id>S::DialHoldSwap && s.id<=S::DialDistance && !b.read(S::DialEnabled,0)) return "Turn on Pick with your hand to adjust this.";
    if(s.id==S::DialTravel && b.read(S::DialDirectionOnly,0)) return "Turn off Direction only to use hand travel.";
    if(s.id==S::HudHandFollow && b.read(S::HudHandFace,0)==0) return "Set Panel faces to a watch to place it on the wrist.";
    return nullptr;
}
} // namespace bvr::b1r::menu
