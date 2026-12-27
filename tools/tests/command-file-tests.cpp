// command-file-tests.cpp - host tests for src/game/bioshock1r/command_file.h, which decides
// whether BS1's command.txt is run.
// Run with `.\tools\host-test.ps1 command-file`.
//
// What it pins: a command left from an earlier run never runs at the next start, while one sent
// between the start and the first poll does, and every later write runs once.
#include "game/bioshock1r/command_file.h"

#include <cstdio>

static int g_checks = 0, g_fails = 0;

static void expect(bool got, bool want, const char* what) {
    ++g_checks;
    if (got == want) return;
    ++g_fails;
    printf("  FAIL %s: got %s want %s\n", what, got ? "run" : "skip", want ? "run" : "skip");
}

int main() {
    const uint64_t start = 1000;
    {
        bvr::b1r::CommandFileGate g;
        expect(g.take(400, start), false, "a file from an earlier run, first poll");
        expect(g.take(400, start), false, "the same file, second poll");
        expect(g.take(1500, start), true, "a new command after it");
        expect(g.take(1500, start), false, "the same command again");
        expect(g.take(1600, start), true, "the next command");
    }
    {
        bvr::b1r::CommandFileGate g;
        expect(g.take(1003, start), true, "a command sent after the start, before the first poll");
        expect(g.take(1003, start), false, "the same command again");
    }
    printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
