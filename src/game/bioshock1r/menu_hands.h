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

} // namespace bvr::b1r
