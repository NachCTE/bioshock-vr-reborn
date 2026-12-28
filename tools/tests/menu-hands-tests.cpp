// menu-hands-tests.cpp - host tests for src/game/bioshock1r/menu_hands.h (hands or controllers over a menu) and for
// game_ray_to_xr, which puts the game's fire ray back into the headset's space for the menu's beam.
// Run `.\tools\host-test.ps1 menu-hands`.
#include "game/bioshock1r/frame_context.h"
#include "game/bioshock1r/menu_hands.h"

#include <cmath>
#include <cstdio>

using namespace bvr::b1r;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what, double got, double want) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s: got %.5f want %.5f\n", what, got, want);
    }
}

static float dist(const float a[3], const float b[3]) {
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

int main() {
    // Never both: whatever is asked for, the beam leaves drawn hands or the hands are hidden, not the two at once.
    for (int i = 0; i < 16; ++i) {
        const bool over = i & 1, controllers = i & 2, drawn = i & 4, f10 = i & 8;
        const MenuHands m = menu_hands(over, controllers, drawn, f10);
        check(!(m.point && m.hide), "point and hide exclude each other", i, i);
        check(over || (!m.point && !m.hide), "no menu over the world changes nothing", i, i);
        check(!m.point || drawn, "hands that are not drawn do not point", i, i);
        check(!f10 || !m.hide, "F10 keeps the hands", i, i);
    }
    check(menu_hands(true, false, true, false).point, "Hands: the drawn hand points", 0, 1);
    check(!menu_hands(true, false, false, false).point, "Hands, none drawn: the controller points", 1, 0);
    check(menu_hands(true, true, true, false).hide, "Controllers: the hands are hidden", 0, 1);

    // What goes away with the hands: they, the weapon, and what hangs on either (the actors here are only addresses).
    const int hands = 0, gun = 0, drum = 0, chair = 0, level = 0;
    check(hidden_with(&hands, &level, nullptr, {&hands, nullptr, &gun}), "hidden: the hands", 0, 1);
    check(hidden_with(&gun, &hands, nullptr, {&hands, nullptr, &gun}), "hidden: the weapon", 0, 1);
    check(hidden_with(&drum, &gun, nullptr, {&hands, nullptr, &gun}), "hidden: a magazine on the weapon", 0, 1);
    check(hidden_with(&drum, &level, &gun, {&hands, nullptr, &gun}), "hidden: the second link counts too", 0, 1);
    check(!hidden_with(&chair, &level, nullptr, {&hands, nullptr, &gun}), "the world stays", 1, 0);
    check(!hidden_with(&chair, nullptr, nullptr, {&hands, nullptr, nullptr}), "no weapon: a loose thing stays", 1, 0);
    check(!hidden_with(nullptr, nullptr, nullptr, {&hands, nullptr, &gun}), "a draw without an actor stays", 1, 0);

    // No menu shows the aim lasers, and they come back when it closes.
    check(aids_hidden(false, false, true, false, false), "a menu: no laser from the gun or the plasmid, hands shown or not", 0, 1);
    check(!aids_hidden(false, false, false, false, false), "the menu closed: the lasers are back", 1, 0);
    check(aids_hidden(true, false, false, false, false), "nothing to aim with: no laser, menu or not", 0, 1);
    check(aids_hidden(false, false, false, true, false), "a rescue with a gun still equipped: no laser hangs in the scene", 0, 1);
    check(aids_hidden(false, false, false, false, true), "the research camera in the hand: no beam over its screen", 0, 1);

    // ... and stay away from the death until the Vita-Chamber the player wakes in opens.
    struct Step { const wchar_t* pawn; const wchar_t* door; bool hidden; };
    bool out = false;
    for (const Step& s : {Step{L"ShockPlayer", L"DoorClosed", false}, // alive beside a closed chamber
                          Step{L"Dying", L"DoorClosed", true}, Step{L"Teleporting", L"DoorClosed", true},
                          Step{L"Dead", L"DoorClosed", true}, Step{L"ShockPlayer", L"DoorClosed", true}, // awake inside
                          Step{L"ShockPlayer", L"DoorOpening", false}, Step{L"ShockPlayer", L"DoorOpen", false},
                          Step{L"ShockPlayer", L"DoorClosed", false},  // the door shut behind the player
                          Step{L"Dying", L"", true}, Step{L"ShockPlayer", L"", false}}) { // dead, then a save loaded
        out = out_of_play(out, dead_state(s.pawn), s.door);
        check(aids_hidden(false, out, false, false, false) == s.hidden, "a death: the lasers hide until the chamber opens", s.hidden, !s.hidden);
    }

    // A controller mapped into the game and back is where it was, pointing the same way, with the head anchor in it.
    float worst = 0.0f, worstDir = 0.0f, leastNoAnchor = 1000.0f;
    for (int camYaw = 0; camYaw < 65536; camYaw += 8192)
    for (int recenter = -2; recenter <= 2; ++recenter)
    for (int pitch = -60; pitch <= 60; pitch += 30)
    for (int yaw = -150; yaw <= 150; yaw += 50) {
        FrameContext c;
        c.baseX = -31000.0f; c.baseY = 2100.0f; c.baseZ = 8260.0f;
        c.anchorX = 3.0f; c.anchorY = -2.0f; c.anchorZ = 9.0f;
        c.camYaw = camYaw;
        c.driveYawOffsetRad = 0.3f;
        c.recenterYawRad = 0.7f * static_cast<float>(recenter);
        c.recenterPx = 0.2f; c.recenterPy = 1.6f; c.recenterPz = -0.1f;
        c.worldScale = 80.0f;
        const float pos[3] = {0.25f, 1.3f, -0.4f};
        float q[4];
        xr_local_trim_quat(static_cast<float>(pitch) / kRadToDeg, static_cast<float>(yaw) / kRadToDeg, 0.0f, q);
        const float fwd[3] = {0.0f, 0.0f, -1.0f};
        float want[3], start[3], dir[3];
        quat_rotate(q[0], q[1], q[2], q[3], fwd, want);
        const GamePose ray = ray_pose_from_xr(c, pos, q, 0.0f, 0.0f);
        game_ray_to_xr(c, ray.loc, ray.rot, start, dir);
        worst = fmaxf(worst, dist(start, pos));
        worstDir = fmaxf(worstDir, dist(dir, want));
        // Negative control: a map that forgets the anchor starts the beam beside the hand.
        float bare[3];
        game_point_to_xr(c, ray.loc, bare);
        leastNoAnchor = fminf(leastNoAnchor, dist(bare, pos));
    }
    check(worst < 0.001f, "the beam starts at the hand (m)", worst, 0);
    check(worstDir < 0.005f, "the beam points as the hand does", worstDir, 0);
    check(leastNoAnchor > 0.1f, "a map without the anchor is caught (m)", leastNoAnchor, 0.12);

    // The left hand pointed in the last menu (0). The next one opens on the gun's hand (1), and a trigger can take it again.
    check(menu_hand(0, false, true) == 1, "a menu opens with the pointer on the gun's hand", menu_hand(0, false, true), 1);
    check(menu_hand(0, true, true) == 0, "the hand that took the pointer keeps it while the menu is up", menu_hand(0, true, true), 0);
    check(menu_hand(0, true, false) == 0, "closing moves nothing", menu_hand(0, true, false), 0);

    printf("menu-hands: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
