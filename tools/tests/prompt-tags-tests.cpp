// prompt-tags-tests.cpp - the game's prompt button tags rewritten (src/game/bioshock1r/prompt_tags.h).
#include "game/bioshock1r/prompt_tags.h"

#include <cstdio>
#include <cstring>
#include <string>

using bvr::b1r::prompt_tags::rewrite;

static int g_checks = 0, g_fails = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("  FAIL %s\n", what);
    }
}

static std::string label(const char* tag) {
    if (!strcmp(tag, "Y")) return "<img src=Button_B>"; // jump on Touch B
    if (!strcmp(tag, "LB")) return "[L-Grip]";
    if (!strcmp(tag, "X")) return "<img src=Button_X>"; // unchanged
    return "";
}

int main() {
    std::string out;
    check(rewrite("Press <img src=Button_Y> to JUMP.", &out, label) && out == "Press <img src=Button_B> to JUMP.",
          "a face button becomes the Touch button that sends it");
    check(rewrite("Hold <img src=Button_LB> or <img src=Button_Y>", &out, label) &&
              out == "Hold [L-Grip] or <img src=Button_B>",
          "every tag in one prompt");
    check(!rewrite("Press <img src=Button_X> to LOAD.", &out, label) && out == "Press <img src=Button_X> to LOAD.",
          "a button already on its own Touch button is left alone (no change reported)");
    check(!rewrite("Use <img src=Button_DPad> to CHANGE AMMO", &out, label) &&
              out == "Use <img src=Button_DPad> to CHANGE AMMO",
          "a tag with no label is left alone");
    check(!rewrite("Press <img src=Button_Y", &out, label) && out == "Press <img src=Button_Y",
          "an unterminated tag is left as it is");
    check(!rewrite("No tags here", &out, label) && out == "No tags here", "plain text");
    // NEGATIVE CONTROL: a label function that changes nothing reports no change on the same text
    check(!rewrite("Press <img src=Button_Y>", &out, [](const char*) { return std::string(); }),
          "control: no labels, no change");
    std::wstring w;
    check(rewrite(L"Press <img src=Button_Y> to JUMP.", &w, label) && w == L"Press <img src=Button_B> to JUMP.",
          "wide text too");
    printf("prompt-tags: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
