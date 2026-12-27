// item-size-tests.cpp - host tests for src/game/bioshock1r/item_size.h, which of the level's actors the BS1 pickup
// size reaches and how large each gets. Run `.\tools\host-test.ps1 item-size`.
#include "game/bioshock1r/item_size.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace bvr::b1r::item_size;

static int g_checks = 0, g_fails = 0;
static void kind(const wchar_t* cls, Kind want) {
    ++g_checks;
    if (kind_of(cls) != want) {
        ++g_fails;
        printf("  FAIL %ls: got kind %d want %d\n", cls ? cls : L"(null)", int(kind_of(cls)), int(want));
    }
}
static void close(const char* what, double got, double want) {
    ++g_checks;
    if (std::fabs(got - want) > 0.001) {
        ++g_fails;
        printf("  FAIL %s: got %.4f want %.4f\n", what, got, want);
    }
}

int main() {
    kind(L"PistolPickup", Kind::Pickup);
    kind(L"wrenchpickup", Kind::Pickup); // the engine keeps the case a name was first seen in
    kind(L"Smoking_Pipe", Kind::Pickup);
    kind(L"NarrativeCollectibleItem_Deco", Kind::Pickup);
    kind(L"SpawnedMeleeThugWrench", Kind::SplicerWrench);

    kind(nullptr, Kind::None);
    kind(L"Wrench", Kind::None); // the player's own: bones.cpp sizes it
    kind(L"SpawnedMeleeThugClub", Kind::None);
    kind(L"SpawnedRangedAggressorPistolWeapon", Kind::None);
    kind(L"ElectrifiedThugWrench", Kind::None); // an effect
    kind(L"PickupSpawner", Kind::None);

    // Whatever the weapon size, the splicer's wrench is as long as the player's.
    for (float held : {1.0f, 0.88f, 0.71f})
        close("splicer's wrench against the player's, UU", 61.0 * factor(Kind::SplicerWrench, 0.66f, held), 49.8 * held);
    close("a pickup follows the pickup size only", factor(Kind::Pickup, 0.66f, 0.71f), 0.66);
    close("anything else keeps its size", factor(Kind::None, 0.66f, 0.71f), 1.0);

    printf("item-size-tests: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
