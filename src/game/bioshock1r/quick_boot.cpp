#include "game/bioshock1r/quick_boot.h"

#include "core/util/log.h"
#include "game/bioshock1r/console_exec.h"
#include "game/bioshock1r/screens.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <string>

namespace bvr::b1r::quick_boot {
namespace {

constexpr uint64_t kLoadTimeoutMs = 120000;

enum class State { Start, Loading, Done };
State g_state = State::Start;
uint64_t g_loadMs = 0;

std::wstring newest_save() {
    std::wstring newest;
    PWSTR documents = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents))) {
        WIN32_FIND_DATAW file;
        FILETIME best{};
        const HANDLE find =
            FindFirstFileW((std::wstring(documents) + L"\\BioshockHD\\BioShock\\SaveGames\\*.bsb").c_str(), &file);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (CompareFileTime(&file.ftLastWriteTime, &best) <= 0) continue;
                best = file.ftLastWriteTime;
                newest = file.cFileName;
            } while (FindNextFileW(find, &file));
            FindClose(find);
        }
    }
    CoTaskMemFree(documents);
    return newest.substr(0, newest.rfind(L'.'));
}

// The console command the launch arguments ask for, or an empty one.
std::wstring requested_command() {
    std::wstring command;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; ++i) {
        if (!_wcsicmp(argv[i], L"-loadsave")) {
            const std::wstring save = newest_save();
            if (save.empty()) BVR_LOG("[quickboot] no saved game found - the game starts as usual");
            else command = L"LOADGAME " + save;
        } else if (!_wcsnicmp(argv[i], L"-loadsave=", 10) && argv[i][10]) {
            command = std::wstring(L"LOADGAME ") + (argv[i] + 10);
        } else if (!_wcsnicmp(argv[i], L"-loadmap=", 9) && argv[i][9]) {
            command = std::wstring(L"open ") + (argv[i] + 9);
        }
    }
    LocalFree(argv);
    return command;
}

} // namespace

bool on_calcview() {
    if (g_state == State::Done) return false;
    const wchar_t* map = screens::map_name();
    if (!*map) return true;
    const bool entry = !wcscmp(map, L"Entry");
    if (g_state == State::Start) {
        const std::wstring command = entry ? requested_command() : L"";
        if (command.empty()) {
            g_state = State::Done;
            return false;
        }
        char text[200];
        sprintf_s(text, "%.190ls", command.c_str());
        console_exec::run_engine(text);
        g_loadMs = GetTickCount64();
        g_state = State::Loading;
        return true;
    }
    if (entry && GetTickCount64() - g_loadMs < kLoadTimeoutMs) return true;
    g_state = State::Done;
    if (entry) BVR_LOG("[quickboot] nothing loaded - on to the main menu");
    else BVR_LOG("[quickboot] %ls is up after %llu ms", map, GetTickCount64() - g_loadMs);
    return false;
}

} // namespace bvr::b1r::quick_boot
