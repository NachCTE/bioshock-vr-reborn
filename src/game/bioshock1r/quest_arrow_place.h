#pragma once
// Where the game's quest arrow stands before the eyes. Pure math (uu, 100 to the meter).

namespace bvr::b1r::quest_arrow {

// The game holds it 20 to 29 uu ahead (GPSOffset* on the player), where the two eyes see it 12 to 18 degrees apart: two
// arrows on whatever is behind. This many times farther out, and as many times bigger, it looks as big and as high.
constexpr float kFarther = 8.0f;

// An offset from the view, x forward. Moved once: a saved game may bring back a moved one. False = left alone.
inline bool move_out(float offset[3]) {
    if (!(offset[0] > 5.0f && offset[0] < 60.0f)) return false;
    for (int i = 0; i < 3; ++i) offset[i] *= kFarther;
    return true;
}

} // namespace bvr::b1r::quest_arrow
