// Restore defaults / backup / restore backup of BS1's settings files (game/bioshock1r/config_files.h).
#include "game/bioshock1r/config_files.h"
#include <cstdio>
#include <cstdlib>

namespace cf = bvr::b1r::config_files;
namespace fs = std::filesystem;

#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

static void put(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
static std::string get(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return in ? std::string(std::istreambuf_iterator<char>(in), {}) : std::string("<missing>");
}

int main() {
    const fs::path dir = fs::temp_directory_path() / "bvr-config-files-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::vector<cf::File> defaults = {{"vrpreset.ini", "default-preset"}, {"menu-settings.ini", "default-menu"}};

    put(dir / "vrpreset.ini", "mine");
    put(dir / "render-size.ini", "old-size"); // a leftover no default ships
    put(dir / "other.txt", "not ours");

    // Nothing scheduled: nothing changes. Restoring without a backup is refused.
    CHECK(cf::apply_pending(dir, defaults, "t0") == cf::Pending::None);
    CHECK(get(dir / "vrpreset.ini") == "mine");
    CHECK(!cf::has_backup(dir));
    CHECK(!cf::schedule(dir, cf::Pending::Restore));

    CHECK(cf::backup(dir));
    CHECK(cf::has_backup(dir));

    // Defaults: scheduled only, applied at the next boot, old files kept aside.
    CHECK(cf::schedule(dir, cf::Pending::Defaults));
    CHECK(get(dir / "vrpreset.ini") == "mine");
    CHECK(cf::apply_pending(dir, defaults, "t1") == cf::Pending::Defaults);
    CHECK(get(dir / "vrpreset.ini") == "default-preset");
    CHECK(get(dir / "menu-settings.ini") == "default-menu");
    CHECK(get(dir / "render-size.ini") == "<missing>");
    CHECK(get(dir / "other.txt") == "not ours");
    CHECK(get(dir / "settings-backups" / "before-t1" / "render-size.ini") == "old-size");
    CHECK(cf::apply_pending(dir, defaults, "t2") == cf::Pending::None); // once only

    // Restore: exactly the backed-up set, including removing files made since.
    CHECK(cf::schedule(dir, cf::Pending::Restore));
    CHECK(cf::apply_pending(dir, defaults, "t3") == cf::Pending::Restore);
    CHECK(get(dir / "vrpreset.ini") == "mine");
    CHECK(get(dir / "render-size.ini") == "old-size");
    CHECK(get(dir / "menu-settings.ini") == "<missing>");

    // No defaults to write (a broken build): refuse and leave the files alone.
    CHECK(cf::schedule(dir, cf::Pending::Defaults));
    CHECK(cf::apply_pending(dir, {}, "t4") == cf::Pending::None);
    CHECK(get(dir / "vrpreset.ini") == "mine");

    fs::remove_all(dir);
    std::printf("config-files: ok\n");
    return 0;
}
