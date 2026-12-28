// item-size-tests.cpp - host tests for src/game/bioshock1r/item_size.h, which of the level's actors the BS1 pickup
// size reaches and how large each gets. Run `.\tools\host-test.ps1 item-size`.
#include "game/bioshock1r/item_size.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace bvr::b1r::item_size;

static int g_checks = 0, g_fails = 0;
static void resized(const wchar_t* cls, bool want) {
    ++g_checks;
    if (rule_of(cls).resized != want) {
        ++g_fails;
        printf("  FAIL %ls: resized %d want %d\n", cls ? cls : L"(null)", rule_of(cls).resized, want);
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
    resized(L"BandagesPickup", true);
    resized(L"wrenchpickup", true); // the engine keeps the case a name was first seen in
    resized(L"Smoking_Pipe", true);
    resized(L"ResearchCameraAndFilmPickup", true);
    resized(L"NarrativeCollectibleItem_Deco", true);
    resized(L"SpawnedMeleeThugWrench", true);
    resized(L"SpawnedMeleeThugFlashlight", true);

    resized(nullptr, false);
    resized(L"Wrench", false); // the player's own: bones.cpp sizes it
    resized(L"SpawnedMeleeThugClub", false);
    resized(L"SpawnedRangedAggressorPistolWeapon", false);
    resized(L"ElectrifiedThugWrench", false); // an effect
    resized(L"PickupSpawner", false);

    // As long as the held one, whatever the weapon size, the pickup size and the class's own DrawScale.
    struct { const wchar_t* cls; double mesh, held; } weapons[] = {
        {L"SpawnedMeleeThugWrench", 61.0, 49.8},
        {L"WrenchPickup", 100.6, 49.8},
        {L"PistolPickup", 31.4, 48.0},
        {L"PistolAndStandardBulletPickup", 31.4, 48.0},
        {L"GrenadeLauncherPickup", 124.7, 82.4},
        {L"GrenadeLauncherAndFragGrenadesPickup", 124.7, 82.4},
    };
    for (const auto& w : weapons)
        for (float held : {1.0f, 0.71f})
            for (float classDefault : {1.0f, 2.0f}) {
                char what[96];
                snprintf(what, sizeof what, "%ls against the held one, UU", w.cls);
                close(what, w.mesh * draw_scale(rule_of(w.cls), classDefault, 0.66f, held, 0.4f), w.held * held);
            }
    close("a pickup follows the pickup size only", draw_scale(rule_of(L"CoffeePickup"), 1.5f, 0.66f, 0.71f, 0.4f), 0.99);
    close("so does a weapon no longer than the held one", draw_scale(rule_of(L"ShotgunPickup"), 1.0f, 0.66f, 0.71f, 0.4f), 0.66);
    // The mod draws the pickup's own mesh in the hand, so the two are one size, whatever the pickup size is.
    close("the research camera is the one in the hand",
          draw_scale(rule_of(L"ResearchCameraAndFilmPickup"), 1.0f, 0.66f, 0.71f, 0.4f), 0.4);
    close("its film is a pickup", draw_scale(rule_of(L"FilmPickup"), 1.0f, 0.66f, 0.71f, 0.4f), 0.66);

    printf("item-size-tests: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
