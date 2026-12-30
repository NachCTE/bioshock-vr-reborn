// audio-endpoint-tests.cpp - which of the game's sound outputs is the headset's (core/vr/audio_endpoint.h). Run with
// tools/host-test.ps1 audio-endpoint.
#include "core/vr/audio_endpoint.h"

#include <cstdio>
#include <iterator>

#pragma comment(lib, "ole32")

using namespace bvr::vr;

namespace {

int g_checks = 0;
int g_failed = 0;

void check(const char* what, int got, int want) {
    ++g_checks;
    if (got == want) return;
    ++g_failed;
    std::printf("FAIL %s: %d, want %d\n", what, got, want);
}

constexpr GUID kSpeakers = {0xE6D24B25, 0x4B30, 0x4F04, {0x88, 0xE6, 0xB8, 0xAC, 0x34, 0xA0, 0x99, 0xA5}};
constexpr GUID kUnreadable = {};
constexpr GUID kHeadset = {0x0AF9D2A0, 0x95C1, 0x4CF4, {0x8E, 0x0D, 0x10, 0x27, 0xF7, 0x14, 0xDB, 0xB9}};

}

int main() {
    GUID g{};
    check("an endpoint id parses", audio_endpoint::guid_of(L"{0.0.0.00000000}.{0af9d2a0-95c1-4cf4-8e0d-1027f714dbb9}", g), 1);
    check("its guid is the second part", IsEqualGUID(g, kHeadset), 1);
    check("a bare guid parses", audio_endpoint::guid_of(L"{E6D24B25-4B30-4F04-88E6-B8AC34A099A5}", g), 1);
    check("the bare guid's value", IsEqualGUID(g, kSpeakers), 1);
    check("nothing", audio_endpoint::guid_of(nullptr, g), 0);
    check("an empty answer", audio_endpoint::guid_of(L"", g), 0);
    check("a cut id", audio_endpoint::guid_of(L"{0.0.0.00000000}.{0af9d2a0-95c1", g), 0);
    check("a name", audio_endpoint::guid_of(L"Speakers (Steam Streaming Speakers)", g), 0);

    const GUID list[] = {kSpeakers, kUnreadable, kHeadset};
    const auto at = [&](int i, GUID& out) {
        out = list[i];
        return i != 1;
    };
    const int n = static_cast<int>(std::size(list));
    check("the headset's driver, past one that cannot be read", audio_endpoint::pick(n, kHeadset, 0, at), 2);
    check("the headset is gone: the game's own choice", audio_endpoint::pick(2, kHeadset, 0, at), 0);
    check("no drivers: the game's own choice", audio_endpoint::pick(0, kHeadset, 5, at), 5);
    check("a driver that cannot be read is never taken", audio_endpoint::pick(n, kUnreadable, 7, at), 7);

    std::printf("audio-endpoint: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
