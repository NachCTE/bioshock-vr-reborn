#pragma once
// The camera's height on stairs.
//
// Walking onto a stair, the engine moves the pawn up or down by the whole step (18 UU) in one frame. The game hides it
// with an eye height that eases back, but the head-bob removal takes the camera from the pawn's Location and its fixed
// eye height, so every step reached the headset as a jump. A step is taken into an offset here, and the offset returns
// to zero on a critically damped spring. Only height changes while walking are eased: falls, jumps, lifts, teleports
// and loads pass through at once. The head's own movement never comes through here.
//
// Pure: no engine reads (tools\tests\step-smooth-tests.cpp).

#include <cmath>

namespace bvr::b1r {

struct StepSample {
    const void* pawn = nullptr;
    const void* base = nullptr; // what the pawn stands on
    float baseZ = 0.0f;         // that actor's own height: a lift moves it
    float x = 0.0f, y = 0.0f;
    float feetZ = 0.0f;         // Location minus the collision half height, so a crouch does not change it
    bool walking = false;
};

class StepSmoother {
public:
    // Adds this sample's step. Several samples may share one frame.
    void sample(const StepSample& s) {
        if (!m_have || s.pawn != m_last.pawn) {
            reset();
        } else {
            const float dz = s.feetZ - m_last.feetZ;
            const float dx = s.x - m_last.x, dy = s.y - m_last.y;
            if (std::fabs(dz) > kJumpUu || dx * dx + dy * dy > kJumpAcrossUu * kJumpAcrossUu) {
                reset();
            } else if (s.walking && m_last.walking) {
                const float lift = s.base && s.base == m_last.base ? s.baseZ - m_last.baseZ : 0.0f;
                m_offset -= dz - lift;
                if (m_offset > kMaxOffsetUu) m_offset = kMaxOffsetUu;
                if (m_offset < -kMaxOffsetUu) m_offset = -kMaxOffsetUu;
            }
        }
        m_last = s;
        m_have = true;
    }

    // Once per frame.
    void advance(float dt) {
        if (!(dt > 0.0f)) return;
        if (dt > kGapS) { // a pause, a load or a cutscene: nothing from before it is worth easing
            reset();
            m_have = false;
            return;
        }
        const float k = m_velocity + kOmega * m_offset;
        const float e = std::exp(-kOmega * dt);
        m_offset = (m_offset + k * dt) * e;
        m_velocity = (m_velocity - kOmega * k * dt) * e;
    }

    // What to add to the camera's height.
    float offset() const { return m_offset; }

private:
    static constexpr float kOmega = 18.0f;        // 1/s: a step settles in about a quarter of a second
    static constexpr float kMaxOffsetUu = 36.0f;  // two steps
    static constexpr float kJumpUu = 60.0f;       // more than walking can climb in one frame
    static constexpr float kJumpAcrossUu = 150.0f;
    static constexpr float kGapS = 0.25f;

    void reset() { m_offset = m_velocity = 0.0f; }

    StepSample m_last;
    float m_offset = 0.0f, m_velocity = 0.0f;
    bool m_have = false;
};

} // namespace bvr::b1r
