#pragma once
// Which of a level's actors are hands left over from a saved game (second_hands.cpp): of the game's hands' class, and
// neither the game's hands, nor the mod's own second hands, nor hands a pawn owns. Pure; the reads come from the caller.

namespace bvr::b1r::stray_hands {

// at(i): the level's i-th actor or null. class_of(a), ours(a), pawns(a): its class, the mod's own, owned by a pawn.
// Fills `out` (at most `max`) and returns how many. Nothing without the game's hands to compare with.
template <class At, class ClassOf, class Ours, class Pawns>
int find(int num, const void* mainHands, At at, ClassOf class_of, Ours ours, Pawns pawns, void** out, int max) {
    const void* const cls = mainHands ? class_of(mainHands) : nullptr;
    int n = 0;
    for (int i = 0; cls && i < num && n < max; ++i) {
        void* const a = at(i);
        if (a && a != mainHands && class_of(a) == cls && !ours(a) && !pawns(a)) out[n++] = a;
    }
    return n;
}

} // namespace bvr::b1r::stray_hands
