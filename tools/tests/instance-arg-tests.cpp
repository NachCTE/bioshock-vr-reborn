// instance-arg-tests.cpp - host tests for src/core/util/instance_arg.h, the
// -bvrinst=<name> switch that gives a parallel copy of the game its own data dir.
// Run with `.\tools\host-test.ps1 instance-arg`.
//
// What it pins: the name is found wherever the switch sits on the line, quoting
// ends it, and every name that could leave the data dir (a separator, a dot, an
// over-long name) rejects the switch instead of being trimmed into something
// else. Negative control: a lookalike switch glued to another argument is NOT
// taken, so a passing "found" check is evidence.
#include "core/util/instance_arg.h"

#include <cstdio>
#include <cwchar>

static int g_checks = 0, g_fails = 0;

static void expect(const wchar_t* cmdline, const wchar_t* want) {
    ++g_checks;
    wchar_t got[bvr::instance_arg::kMaxName + 1] = L"(unset)";
    const bool found = bvr::instance_arg::parse(cmdline, got, sizeof(got) / sizeof(got[0]));
    const bool ok = want ? (found && wcscmp(got, want) == 0) : !found;
    if (!ok) {
        ++g_fails;
        printf("  FAIL [%ls]: got %ls want %ls\n", cmdline, found ? got : L"(none)",
               want ? want : L"(none)");
    }
}

int main() {
    expect(L"BioshockHD.exe -nointro -loadmap=VRTest", nullptr);
    expect(L"BioshockHD.exe -bvrinst=a", L"a");
    expect(L"BioshockHD.exe -nointro -BVRINST=plasmid-fix_2 -fpscap 10", L"plasmid-fix_2");
    expect(L"\"G:\\Build\\a\\BioshockHD.exe\" \"-bvrinst=b\" -nointro", L"b");
    expect(L"x -bvrinst=", nullptr);
    expect(L"x -bvrinst=..\\..\\Windows", nullptr);
    expect(L"x -bvrinst=a/b", nullptr);
    expect(L"x -bvrinst=a.b", nullptr);
    expect(L"x -bvrinst=abcdefghijabcdefghijabcdefghijab", L"abcdefghijabcdefghijabcdefghijab");
    expect(L"x -bvrinst=abcdefghijabcdefghijabcdefghijabc", nullptr);
    // Negative control: glued to another argument, so not a switch.
    expect(L"x -map=VRTest-bvrinst=a", nullptr);
    // Buffer too small for the name: rejected, never truncated.
    {
        ++g_checks;
        wchar_t small[3];
        if (bvr::instance_arg::parse(L"x -bvrinst=abc", small, 3)) {
            ++g_fails;
            printf("  FAIL small buffer accepted a 3-char name\n");
        }
    }

    printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
