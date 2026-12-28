#pragma once
// The F10 Hands tab's picture of the hands and what they hold (issue #208). While the tab is open, each of the game's
// draws of the first-person hands and weapon is drawn once more into a picture of the mod's own, from a camera that
// stands by the hand (held_preview_math.h): the same vertices and the same texture, so it is exactly what the player
// holds, in the pose and size it is drawn at. Nothing is read from the game's files.
#include <cstdint>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace bvr::b1r::held_preview {

// Render thread, in temporal's draw tap: before each game DrawIndexed (ahead of anything that moves the viewmodel's
// depth range), and at each depth-stencil clear.
void before_draw(ID3D11DeviceContext* ctx, unsigned indexCount, unsigned startIndex, int baseVertex);
void on_clear(ID3D11DeviceContext* ctx, unsigned flags);
// Game thread, every frame: which gun is held, for the picture's framing.
void tick();

// The picture, twice as wide as high: the left hand, then the right. Asking for it is what keeps it drawn. Null until
// the hands have been drawn. Render thread.
ID3D11ShaderResourceView* picture(ID3D11DeviceContext* ctx);
// Frees it. Render thread.
void release();

} // namespace bvr::b1r::held_preview
