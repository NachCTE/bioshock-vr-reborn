#pragma once
#include <imgui.h>
struct ID3D11Device;

namespace bvr::b1r::menu::theme {
// The F10 panel's flat look: rounded cards, switches, Segoe UI and no art. Off by default, so the launcher,
// which compiles this file too, keeps the painted one. Set it before initialize().
void set_flat(bool flat);
void initialize(ID3D11Device* device);
void begin(float scale, float textScale);
void end();
void background();
void title();
void subtitle();
void rule();
void note(const char* text);
bool button(const char* label, ImVec2 size = {}, bool selected = false);
// In the flat look, `step` adds - and + buttons with the value beside them, and gets -1 or +1 when one was pressed.
// The slider is always the last item, so IsItemDeactivatedAfterEdit refers to it.
bool slider(const char* id, float* value, float minimum, float maximum, const char* format, int* step = nullptr);
// What one press of - (-1) or + (+1) makes of a value, rounded to what the format shows.
float stepped_value(float value, int direction, float minimum, float maximum, const char* format);
float stepper_height(); // the height of a slider with - and + (they are square)
bool section(const char* label);
float unit(float value);
// The rest is for the flat look only.
void toggle(const char* id, bool* value); // a switch: compare the value to see a press
bool nav(const char* label, bool selected, float maxHeight);
// A rounded card that sizes itself to its content; returns whether it is open. Always call card_end().
bool card_begin(const char* title, bool startOpen);
void card_end();
ImU32 bar_color();
ImU32 line_color();
ImVec4 accent_color();
bool assets_loaded();
// Frees the GPU art (issue #79: the 32-bit address space); begin() loads it again. Same thread as begin().
void release_art();
} // namespace bvr::b1r::menu::theme
