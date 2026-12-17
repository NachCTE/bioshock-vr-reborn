# 2026-07-23 - Adapter-drawn debug UI through the seam

**2026-07-23 · Adapter-drawn debug UI through the seam** (`IGameAdapter::drawDebugUi`). The
overlay calls it via the interface; all engine-semantic UI (Unreal units, FRotator degrees,
FOV offsets) stays inside `game/bioshock1r/`, next to the hook state it displays - which also
keeps the atomics' thread-safety surface in one file. `core/ui` includes only the seam header
(no addresses, no engine knowledge), so the layering rule holds. Rejected: a shared POD debug
struct in core (leaks engine semantics) and overlay including bioshock1r headers directly
(rule violation).
