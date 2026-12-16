# 2026-07-29 - the version string is generated, never hand-edited

**2026-07-29 (session 23): the version string is generated, never hand-edited.**
`BVR_VERSION` was a `#define` in `framework.h` and shipped "0.1.0" across v0.1.0,
v0.2.0 AND v0.3.0, which made an external crash report unattributable to a release
and cost a whole session to resolve by PE-timestamp forensics. It now comes from
`project(BioshockVR VERSION ...)` via `cmake/GenerateVersion.cmake`, regenerated
before every build and stamped with `git describe --tags --always --dirty`; the
startup log also prints the DLL's own PE TimeDateStamp and an `env:` line (OS build,
cores, RAM, host LAA). Consequence accepted: the version now lives in CMakeLists.txt
and a release requires bumping it there, so the tag and the binary cannot diverge
silently. Bumping it anywhere else is a bug.
