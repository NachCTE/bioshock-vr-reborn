#pragma once
// 2026-12-11: the game's prompt button tags, rewritten (button_prompts.h). Pure text: the label for a tag comes from
// the caller. Host suite tools\tests\prompt-tags-tests.cpp.
#include <string>

namespace bvr::b1r::prompt_tags {

// `in` with every `<img src=Button_<tag>>` replaced by label(tag); a label that is empty, or the tag itself, leaves it
// as it was. False when nothing changed.
template <class Ch, class LabelFn>
bool rewrite(const Ch* in, std::basic_string<Ch>* out, LabelFn label) {
    static const char kOpen[] = "<img src=Button_";
    bool changed = false;
    out->clear();
    for (size_t i = 0; in[i];) {
        size_t k = 0;
        while (kOpen[k] && in[i + k] == static_cast<Ch>(kOpen[k])) ++k;
        if (!kOpen[k]) {
            char tag[16] = {};
            size_t j = i + k, n = 0;
            while (in[j] && in[j] != '>' && n + 1 < sizeof tag) tag[n++] = static_cast<char>(in[j++]);
            if (in[j] == '>') {
                const std::string orig = std::string(kOpen) + tag + ">";
                const std::string l = label(tag);
                const std::string& use = !l.empty() && l != orig ? l : orig;
                changed = changed || &use == &l;
                for (char c : use) out->push_back(static_cast<Ch>(c));
                i = j + 1;
                continue;
            }
        }
        out->push_back(in[i++]);
    }
    return changed;
}

} // namespace bvr::b1r::prompt_tags
