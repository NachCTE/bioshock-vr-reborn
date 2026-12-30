// F10 "Restore defaults" / "Create backup" / "Restore backup" for BS1's settings files.
// A restore is only SCHEDULED in game and applied at the next boot, before anything reads a setting, so no save
// made by the running session can overwrite what was restored. Pure file logic: tools/tests/config-files-tests.cpp.
#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace bvr::b1r::config_files {
namespace fs = std::filesystem;

// Every file of the data folder that carries a BS1 setting.
inline constexpr const char* kManaged[] = {"menu-settings.ini", "vrpreset.ini", "hands.ini", "weapons.ini",
    "BioshockVR.ini", "render-size.ini", "hud-elements.ini", "controller-preview.ini"};

struct File { std::string name, content; };
enum class Pending { None, Defaults, Restore };

inline fs::path backup_dir(const fs::path& data) { return data / "config-backup"; }
inline fs::path marker(const fs::path& data) { return data / "config-pending.txt"; }

inline bool has_backup(const fs::path& data) {
    std::error_code ec;
    return fs::is_directory(backup_dir(data), ec);
}

// Copies the managed files that exist in `from` into `to`.
inline bool copy_managed(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_directories(to, ec);
    if (ec) return false;
    for (const char* name : kManaged) {
        const bool there = fs::exists(from / name, ec);
        if (ec) return false;
        if (there && !fs::copy_file(from / name, to / name, fs::copy_options::overwrite_existing, ec)) return false;
    }
    return true;
}

// One slot. Built beside it first, so a failed backup keeps the previous one.
inline bool backup(const fs::path& data) {
    const fs::path fresh = data / "config-backup.tmp";
    std::error_code ec;
    fs::remove_all(fresh, ec);
    if (!copy_managed(data, fresh)) return false;
    fs::remove_all(backup_dir(data), ec);
    if (ec) return false;
    fs::rename(fresh, backup_dir(data), ec);
    return !ec;
}

inline bool schedule(const fs::path& data, Pending what) {
    if (what == Pending::None || (what == Pending::Restore && !has_backup(data))) return false;
    std::ofstream out(marker(data), std::ios::binary | std::ios::trunc);
    out << (what == Pending::Defaults ? "defaults" : "restore");
    out.close();
    return !out.fail();
}

inline Pending pending(const fs::path& data) {
    std::ifstream in(marker(data), std::ios::binary);
    std::string word;
    in >> word;
    return word == "defaults" ? Pending::Defaults : word == "restore" ? Pending::Restore : Pending::None;
}

// Boot only. Returns what was applied; None when nothing was scheduled or it failed (the mark then stays).
// The current files are first copied to settings-backups/before-<stamp>.
inline Pending apply_pending(const fs::path& data, const std::vector<File>& defaults, const std::string& stamp) {
    const Pending what = pending(data);
    if (what == Pending::None) return what;
    if (what == Pending::Defaults ? defaults.empty() : !has_backup(data)) return Pending::None;
    if (!copy_managed(data, data / "settings-backups" / ("before-" + stamp))) return Pending::None;
    std::error_code ec;
    for (const char* name : kManaged) {
        fs::remove(data / name, ec); // a file the source lacks must not survive
        if (ec) return Pending::None;
        if (what == Pending::Restore) {
            const bool there = fs::exists(backup_dir(data) / name, ec);
            if (ec || (there && !fs::copy_file(backup_dir(data) / name, data / name, ec))) return Pending::None;
        }
    }
    if (what == Pending::Defaults) {
        for (const File& f : defaults) {
            std::ofstream out(data / f.name, std::ios::binary | std::ios::trunc);
            out << f.content;
            out.close();
            if (out.fail()) return Pending::None;
        }
    }
    fs::remove(marker(data), ec);
    return what;
}

} // namespace bvr::b1r::config_files
