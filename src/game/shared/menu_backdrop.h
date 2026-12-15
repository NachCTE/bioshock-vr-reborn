#pragma once

#include <cstdint>

namespace bvr::game {

// The movie behind the main menu. The engine fits it to the width of a 1440x1080 canvas that it stretches over the frame
// as it does the menu, with black above and below. This fills the canvas: the full height, the sides cut off. Each game
// says where its GUI controller keeps the sizes. Game thread only.
class MenuBackdrop {
public:
    virtual ~MenuBackdrop() = default;
    void tick(bool mainMenu);

protected:
    // Bink43XOffsetOverride, BinkXOffsetOverride, BinkYOffsetOverride, BinkWidthOverride, BinkHeightOverride.
    static constexpr int kFields = 5;
    // False while the controller is not there.
    virtual bool find(int32_t* (&field)[kFields]) = 0;

private:
    bool on_ = false;
};

} // namespace bvr::game
