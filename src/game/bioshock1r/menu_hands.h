#pragma once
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

// No laser and no reticle: nothing to aim with (`unarmed`: empty hands, or a scene owns the view), or a menu hides the
// hands they come from.
constexpr bool aids_hidden(bool unarmed, const MenuHands& menu) { return unarmed || menu.hide; }

// The head owns the view's pitch, so the right stick's Y never reaches the game - except in a menu screen over the live
// world, which scrolls its text with it (the journal, the manual). `panel`: a menu screen is up; a scripted scene or a
// bathysphere ride (`scene`) pushes the pause movie with no menu to scroll.
constexpr bool head_owns_pitch(bool driving, bool panel, bool scene) { return driving && (!panel || scene); }

} // namespace bvr::b1r
