#pragma once

// The -bvrinst=<name> command-line switch: one game folder, several running
// copies of the game, each with its own mod build and its own data dir
// (%LOCALAPPDATA%\BioshockVR[\<game>]\inst\<name>). Without it a second copy
// shares command.txt, the log and the simulator state with the first one.
//
// Pure (no Win32), so tools/tests/instance-arg-tests.cpp can run it on the host.

#include <cstddef>
#include <cwctype>

namespace bvr::instance_arg {

constexpr size_t kMaxName = 32;

// Finds -bvrinst=<name> in a raw command line (GetCommandLineW). The name
// becomes a folder, so only [A-Za-z0-9_-] is accepted; anything else, an empty
// name or one over kMaxName rejects the whole switch. Returns true and writes
// the name (NUL-terminated) into out[cap] when the switch is present and valid.
inline bool parse(const wchar_t* cmdline, wchar_t* out, size_t cap) {
    static const wchar_t kKey[] = L"-bvrinst=";
    constexpr size_t kKeyLen = sizeof(kKey) / sizeof(kKey[0]) - 1;
    if (!cmdline || !out || cap < 2) return false;
    for (const wchar_t* p = cmdline; *p; ++p) {
        // The switch must start an argument, not sit inside another one.
        if (p != cmdline && !std::iswspace(p[-1]) && p[-1] != L'"') continue;
        size_t k = 0;
        while (k < kKeyLen && p[k] && std::towlower(p[k]) == kKey[k]) ++k;
        if (k != kKeyLen) continue;

        const wchar_t* v = p + kKeyLen;
        size_t n = 0;
        for (; v[n] && !std::iswspace(v[n]) && v[n] != L'"'; ++n) {
            const wchar_t c = v[n];
            const bool ok = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                            (c >= L'0' && c <= L'9') || c == L'_' || c == L'-';
            if (!ok || n >= kMaxName || n + 1 >= cap) return false;
            out[n] = c;
        }
        if (n == 0) return false;
        out[n] = 0;
        return true;
    }
    return false;
}

} // namespace bvr::instance_arg
