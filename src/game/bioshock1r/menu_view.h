#pragma once
#include "menu_model.h"
#include <imgui.h>
#include <vector>

namespace bvr::b1r::menu {
struct Hit {
    std::string name;
    ImVec2 min, max;
    ImGuiID id;
    bool disabled;
    std::string window; // offline interaction harness: scroll the owning region into view
};
struct ViewState {
    float pixelPercent = 0;
    Tab tab = Tab::Controls;
    int hand = 1;
    float fontPixels = 0; // the body font of the last frame (the preview checks it tracks the canvas)
};
struct ViewOptions {
    bool expandSections = false; // the preview: long cards start open too
    std::vector<Hit>* hits = nullptr;
    bool* layoutValid = nullptr;
};
void draw(Backend& backend, ViewState& state, const ViewOptions& options = {});
} // namespace bvr::b1r::menu
