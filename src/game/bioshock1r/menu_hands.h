#pragma once
#include <initializer_list>
#include <string_view>

// Over a menu that leaves the live world in view, the game's hands or the controllers: one of the two, never both.
// Pure (tools/tests/menu-hands-tests.cpp).

namespace bvr::b1r {

struct MenuHands {
    bool point; // the beam leaves the drawn hand, and the controller models stay away
    bool hide;  // the hands and what they hold are not drawn
};

// `overWorld`: a menu over the live world is up. `controllers`: what F10 asks for. `drawn`: the game's hands are in view.
// `f10`: the F10 panel is up; it has a beam of its own and brings no controllers, so the hands stay.
constexpr MenuHands menu_hands(bool overWorld, bool controllers, bool drawn, bool f10) {
    return {overWorld && !controllers && drawn, overWorld && controllers && !f10};
}

// The hand that points in a menu, by role: 1 has the gun, in either controller. A menu opens on the gun's hand; then the
// hand that pulled its trigger last keeps it (`hand`). `was`, `open`: a menu was up on the frame before, and is now.
constexpr int menu_hand(int hand, bool was, bool open) { return open && !was ? 1 : hand; }

// What goes with the hidden hands: the hands and the weapon themselves (`roots`, null for none), and any actor hanging on
// one of them (`onA`, `onB`: its two attachment links), such as the Tommy Gun's drum, which is no part of the gun's mesh.
constexpr bool hidden_with(const void* owner, const void* onA, const void* onB, std::initializer_list<const void*> roots) {
    if (!owner) return false;
    for (const void* r : roots)
        if (r && (owner == r || onA == r || onB == r)) return true;
    return false;
}

// The player's pawn is dead: ShockPlayer's states from the death to the revival in the Vita-Chamber.
constexpr bool dead_state(std::wstring_view state) {
    return state.substr(0, 5) == L"Dying" || state.substr(0, 4) == L"Dead" || state.substr(0, 11) == L"Teleporting";
}

// From the death until the Vita-Chamber the player wakes in opens. `was`: the answer of the frame before. `door`: that
// chamber's state; anything but the closed door ends it, a chamber that cannot be read (another save loaded) too.
constexpr bool out_of_play(bool was, bool dead, std::wstring_view door) { return dead || (was && door == L"DoorClosed"); }

// No laser and no reticle: nothing to aim with (`unarmed`: empty hands, or a scene owns the view), a player who is out of
// play (above), a menu over the live world, whether it shows the hands or the controllers: only its pointer shows there,
// hands the game plays a clip of its own on (`handsScripted`: a Little Sister's rescue, an EVE injection), or the
// research camera (`camera`): its screen shows what it is aimed at, and a beam would lie over that screen.
constexpr bool aids_hidden(bool unarmed, bool out, bool overWorld, bool handsScripted, bool camera) {
    return unarmed || out || overWorld || handsScripted || camera;
}

} // namespace bvr::b1r
