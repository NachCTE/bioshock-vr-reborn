#pragma once

#include <cstdint>

namespace bvr::b2r {

// The movie behind the main menu. The engine fits it to the width of a 1440x1080 canvas that it stretches over the frame
// as it does the menu, with black above and below. This fills the canvas: the full height, the sides cut off. Each game
// says where its GUI controller keeps the sizes. Game thread only.
class MenuBackdrop {
public:
    virtual ~MenuBackdrop() = default;
    // `pauseBand`: the pause menu is up in a 16:9 band of this height over the frame's (0: it is not).
    void tick(bool mainMenu, float pauseBand);

protected:
    // Bink43XOffsetOverride, BinkXOffsetOverride, BinkYOffsetOverride, BinkWidthOverride, BinkHeightOverride.
    static constexpr int kFields = 5;
    // False while the controller is not there.
    virtual bool find(int32_t* (&field)[kFields]) = 0;

private:
    bool on_ = false;
    bool wasMain_ = false;
    int32_t written_[kFields]{};
};

} // namespace bvr::b2r
