# 2026-07-29 - adapter dispatch moved to `game/adapter_registry.cpp`, selected by host exe name; host detection is SILENT by contract

**2026-07-29 (session 24, M10): adapter dispatch moved to `game/adapter_registry.cpp`,
selected by host exe name; host detection is SILENT by contract.** The registry owns
`init_adapter()`/`adapter()` (moved verbatim from the BS1 adapter, same fail-soft
semantics: publish even on scan failure so the overlay can show it, unknown host runs
flat with a log line). Host detection is a separate pure function pair
(`detect_host_game()`/`host_data_subdir()`) because framework init needs the per-game
data subdir BEFORE `log::init` runs - so those functions must never log. The
exe-name-to-game mapping lives only in the game layer; core stays exe-name-free.
