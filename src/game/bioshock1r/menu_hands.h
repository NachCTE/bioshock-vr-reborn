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
// play (above), or a menu that hides the hands they come from.
constexpr bool aids_hidden(bool unarmed, bool out, const MenuHands& menu) { return unarmed || out || menu.hide; }

// The head owns the view's pitch, so the right stick's Y never reaches the game - except in a menu screen over the live
// world, which scrolls its text with it (the journal, the manual). `panel`: a menu screen is up; a scripted scene or a
// bathysphere ride (`scene`) pushes the pause movie with no menu to scroll.
constexpr bool head_owns_pitch(bool driving, bool panel, bool scene) { return driving && (!panel || scene); }

} // namespace bvr::b1r
