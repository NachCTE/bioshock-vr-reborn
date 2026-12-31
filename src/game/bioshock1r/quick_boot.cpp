#include "game/bioshock1r/quick_boot.h"

#include "core/util/log.h"
#include "game/bioshock1r/console_exec.h"
#include "game/bioshock1r/screens.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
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

// The console command the launch arguments ask for, or an empty one.
std::wstring requested_command() {
    std::wstring command;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; ++i) {
        if (!_wcsicmp(argv[i], L"-loadsave")) {
            const std::vector<Save> saves = list_saves();
            if (saves.empty()) BVR_LOG("[quickboot] no saved game found - the game starts as usual");
            else command = L"LOADGAME " + std::wstring(saves[0].name.begin(), saves[0].name.end());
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

std::vector<Save> list_saves() {
    std::vector<std::pair<uint64_t, Save>> found;
    PWSTR documents = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents))) {
        WIN32_FIND_DATAW file;
        const HANDLE find =
            FindFirstFileW((std::wstring(documents) + L"\\BioshockHD\\BioShock\\SaveGames\\*.bsb").c_str(), &file);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                char name[MAX_PATH] = "";
                sprintf_s(name, "%.*ls", static_cast<int>(wcsrchr(file.cFileName, L'.') - file.cFileName), file.cFileName);
                FILETIME local{};
                SYSTEMTIME t{};
                FileTimeToLocalFileTime(&file.ftLastWriteTime, &local);
                FileTimeToSystemTime(&local, &t);
                // The game names its own saves by their date; only the others (QuickSave, AutoSave_...) add to it.
                char label[MAX_PATH + 32];
                sprintf_s(label, "%04u-%02u-%02u %02u:%02u:%02u   %s", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                          t.wSecond, name[0] >= '0' && name[0] <= '9' ? "" : name);
                const uint64_t written = (static_cast<uint64_t>(file.ftLastWriteTime.dwHighDateTime) << 32) |
                                         file.ftLastWriteTime.dwLowDateTime;
                found.push_back({written, {name, label}});
            } while (FindNextFileW(find, &file));
            FindClose(find);
        }
    }
    CoTaskMemFree(documents);
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<Save> saves;
    for (auto& entry : found) saves.push_back(std::move(entry.second));
    return saves;
}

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
