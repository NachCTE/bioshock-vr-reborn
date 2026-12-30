# F10 restores settings at the next launch (BS1)

F10 has three buttons above the tabs, so no page hides them: Restore defaults, Create backup and Restore backup.
Settings from an earlier version survive an update, and the game had no way to drop them or to keep a known-good set.

## Choices

- A restore is only scheduled in game, as `config-pending.txt` in the data folder.
The DLL applies it at the next boot, before anything reads a setting.
Applying it live would leave the values read only at boot unchanged, and a later save by the running session could overwrite the restored files.
- "Defaults" means the release calibration in `release/preset-bs1/`, linked into the DLL.
- A restore replaces the whole set in `config_files.h`; a file the source does not have is deleted.
That set includes `render-size.ini`, `hud-elements.ini` and `controller-preview.ini`, which no preset ships and which would otherwise keep an old version's values.
- The replaced files are copied to `settings-backups/before-<time>/` first.
- One backup slot, in `config-backup/`.
Named profiles were considered and dropped as more than is needed.
- BS1 only: the other two games do not have this menu.
