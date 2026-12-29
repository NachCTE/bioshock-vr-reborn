// skin-share-tests.cpp - host tests for src/game/bioshock1r/skin_share_pool.h, which dynamic buffers the second eye keeps
// from the first. Run `.\tools\host-test.ps1 skin-share`.
#include "game/bioshock1r/skin_share_pool.h"

#include <cstdio>

using namespace bvr::b1r;
using namespace bvr::b1r::skin_share;

static int g_checks = 0, g_fails = 0;
static void check(const char* what, bool got, bool want) {
    ++g_checks;
    if (got != want) {
        ++g_fails;
        printf("  FAIL %s: got %d want %d\n", what, got, want);
    }
}

static int skinVtable, otherVtable, bufferVtable, otherBufferVtable;

struct Pair {
    alignas(8) uint8_t stream[0x40] = {};
    alignas(8) uint8_t buffer[0x48] = {};
    Pair(void* streamVt, void* bufferVt, int size = 560) {
        at<void*>(stream, 0) = streamVt;
        at<void*>(buffer, 0) = bufferVt;
        at<void*>(stream, patterns::kStreamBufferOffset) = buffer;
        at<void*>(buffer, patterns::kDynBufferStreamOffset) = stream;
        at<int>(buffer, patterns::kDynBufferSizeOffset) = size;
    }
    // Attached on both sides, or on neither: half a link is the crash this guards against.
    bool attached() {
        const bool s = at<void*>(stream, patterns::kStreamBufferOffset) == buffer;
        const bool b = at<void*>(buffer, patterns::kDynBufferStreamOffset) == stream;
        check("both sides of the link agree", s == b, true);
        return s;
    }
};

int main() {
    alignas(8) static uint8_t device[patterns::kDynPoolSets * patterns::kDynPoolStride + 0x1100];
    Pair skin(&skinVtable, &bufferVtable), sprite(&otherVtable, &bufferVtable), foreign(&skinVtable, &otherBufferVtable);
    Pair unused(&otherVtable, &bufferVtable), index(&otherVtable, &otherBufferVtable), lastSkin(&skinVtable, &bufferVtable);
    Pair lastSprite(&otherVtable, &bufferVtable), gone(&otherVtable, &bufferVtable);
    at<void*>(gone.buffer, patterns::kDynBufferStreamOffset) = nullptr; // its stream was destroyed during the frame

    uint8_t* vertex[] = {sprite.buffer, skin.buffer, foreign.buffer, gone.buffer, unused.buffer};
    uint8_t* second[] = {index.buffer};
    uint8_t* last[] = {lastSkin.buffer, lastSprite.buffer};
    at<uint8_t**>(device, patterns::kDynPoolVertexArrayOffset) = vertex;
    at<int>(device, patterns::kDynPoolVertexUsedOffset) = 4;
    at<uint8_t**>(device, patterns::kDynPoolSecondArrayOffset) = second;
    at<int>(device, patterns::kDynPoolSecondUsedOffset) = 1;
    uint8_t* lastPool = device + (patterns::kDynPoolSets - 1) * patterns::kDynPoolStride;
    at<uint8_t**>(lastPool, patterns::kDynPoolVertexArrayOffset) = last;
    at<int>(lastPool, patterns::kDynPoolVertexUsedOffset) = 2;

    release_all_but_skins(device, &skinVtable, &bufferVtable);
    check("a skinned mesh keeps its buffer", skin.attached(), true);
    check("a camera-facing sprite is filled again", sprite.attached(), false);
    check("a buffer of another class is not trusted", foreign.attached(), false);
    check("a buffer past the used count is left alone", unused.attached(), true);
    check("the second pool is released", index.attached(), false);
    check("the last thread's pool: skin", lastSkin.attached(), true);
    check("the last thread's pool: sprite", lastSprite.attached(), false);
    check("the used count stays", at<int>(device, patterns::kDynPoolVertexUsedOffset) == 4, true);

    check("same level of detail", keep_or_detach(skin.buffer, 560), true);
    check("still attached", skin.attached(), true);
    check("another level of detail", keep_or_detach(skin.buffer, 616), false);
    check("so it is skinned again", skin.attached(), false);

    // Negative control: with the classes unknown nothing may be kept.
    release_all_but_skins(device, nullptr, &bufferVtable);
    check("control: unknown skin class", lastSkin.attached(), false);

    printf("skin-share: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
