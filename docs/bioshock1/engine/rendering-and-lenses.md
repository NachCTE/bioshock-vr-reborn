# BS1 engine notes - Rendering, lenses and the runtime

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## OpenXR runtime facts (this machine)

- **Grip pose vs aim pose (M6, 2026-07-25).** The first in-headset aim test read
  low: the wrist had to be held below where the shot went. The ray was built from
  `/user/hand/*/input/grip/pose`, whose forward axis runs along the controller
  HANDLE, not along the pointing direction - on Touch that is tens of degrees
  apart. `/user/hand/*/input/aim/pose` is the runtime's own pointing ray and is
  what aiming should use; grip stays the right choice for placing a hand/weapon
  MODEL (M7). Both are located every frame now, and the aim path keeps pitch/yaw
  trim offsets on top for personal taste.

- 64-bit ActiveRuntime: `C:\Program Files\Virtual Desktop Streamer\OpenXR\virtualdesktop-openxr.json`
- 32-bit ActiveRuntime (WOW6432Node): `...\virtualdesktop-openxr-32.json` pointing at
  `virtualdesktop-openxr-32.dll` (verified PE machine 0x014C = x86).
- xr_hello32 (2026-07-23): runtime "VirtualDesktopXR" 1.0.10, 31 extensions,
  XR_KHR_D3D11_enable present, 32-bit xrCreateInstance OK.
- **FULL PASS with Quest 3 connected** (2026-07-23): system "Meta Quest 3" (max 16 layers,
  max swapchain 16384x16384), required min feature level 0xB000 (11_0 - same as the game),
  adapter LUID matched RTX 4060, 32-bit D3D11 session created and ran 60 frames.
- OpenXR loader build note: with `DYNAMIC_LOADER=OFF` upstream forces dynamic CRT; we override
  `MSVC_RUNTIME_LIBRARY` back to static in `third_party/CMakeLists.txt` (CRT mismatch otherwise).
- **In-process instance creation verified** (2026-07-23, M2): `core/vr/openxr_runtime.cpp`
  creates the XrInstance inside BioshockHD.exe on VDXR 1.0.10 (~15 ms on the init thread).
  With no headset connected, `xrGetSystem` returns FORM_FACTOR_UNAVAILABLE and the runtime
  retries on a 5 s cooldown from the Present hook - so connecting Virtual Desktop mid-game
  brings the session up without restarting the game.

## D3D11 frame map (DR-3 - in-tree frame inspector; RenderDoc fallback unused)

Captured 2026-07-24 with `core/gfx/frame_inspector` (one-shot full dumps via the
`dumpframe full` seam command; lighthouse save spawn, 1920x1080, option fov 117 and a
second dump with `gfov 137`). Dumps live in `%LOCALAPPDATA%\BioshockVR\framedump_*.txt`
(game-derived - never committed). All RVAs are for build 2022-04-13.

**Render targets (steady-state gameplay frame):**

| RT | Size | DXGI format | Role (evidence) |
|---|---|---|---|
| T2 | 1920x1080 | 26 R11G11B10_FLOAT (RTV+SRV) | **main HDR scene color** - 86 draws, all depth-tested |
| T1 | 1920x1080 | 45 D24_UNORM_S8_UINT (DSV) | **main depth/stencil** (T34 = its 44 R24X8 SRV view) |
| T3/T4 | 960x540 | 26 / 45 | half-res HDR pass + own depth - MOST draws (108): particles/effects/water |
| T0 | 1920x1080 | 28 R8G8B8A8_UNORM (RTV+SRV) | post-tonemap LDR; 71 draws incl. depth-tested forward bits |
| T31/T32 | 1024x1024 | 40 D32_FLOAT / 41 R32_FLOAT | shadow map depth + color |
| T37-T40 | 480x270 | 26 | quarter-res chains (bloom/downsample), no DSV |

Census sanity (lifetime counters in the dump header): DrawIndexed/Draw both fire at
hundreds-of-thousands scale; the game issues NO instanced draws at this spot.

**View-projection constant buffer:** VS **b0**, combined world/view-projection matrix at
**float offset 32-47 (bytes 128-191)** of the captured 256-byte window. Verified by fov
A/B: cells 36/40/44 scale EXACTLY by `tan(117/2)/tan(137/2) = 0.6428` between the two
dumps (proj m00 factor through a combined matrix; camera held still). This is the
independent ground truth that rendered hfov == the UShockUserSettings option value, and
the future patch point for asymmetric per-eye projections (post-v1 backlog).

### Fewer pixels for the same eye: each eye's camera turned (issue #135, default OFF)

A Quest 3 eye through VDXR is 54 deg outward, 40 inward, 44 up and 55 down (`tools/xrsim/quest3-vdxr.ini`).
The engine renders one symmetric frustum, so covering that eye takes 108 deg of hfov at the recommended size's aspect, and about a third of it is outside the eye.
An exact off-centre projection would save 32.5 percent of the pixels, but it needs the engine's projection matrix, the screen-ray block it derives in cb0 (floats 12..18) and the foreground pass patched alike, which has not been reverse engineered.
The option `EyeCant` (F10 > Graphics, or `vrasym on|off`) does without: it turns each eye's render camera to the middle of that eye's own fov (7 deg outward, 5.5 down), renders a symmetric frustum that covers it (`src/game/bioshock1r/eye_cant.h`) and tags the layer's pose with the same turn (`set_eye_cant` in core).
Only the build's own CalcView is turned, so movement, AI and audio keep the head's orientation.

Measured in the simulator (`-Headset quest3`, 1500x1554, 2026-12-30):

- The hfov that covers both eyes drops from 108.1 to 104 deg.
- At the same pixel density the render shrinks from 1500x1554 to 1309x1435, 80.6 percent of the pixels; the mod logs that size, and the user has to pick it, since the option does not resize anything.
- At that size the game's own world lens reads 101 deg and the eye stays covered.
- With the option off and on, against a forced 109 deg symmetric render, the static geometry lands on the same pixels (best shift 0,0 in both eyes), hands included, also with the head turned and rolled, and with DLSS on (there the difference stayed at the noise of the animated light).
- The gain is against a render that covers the whole eye: a game FOV of 100, with no forced headset FOV, renders fewer pixels still and leaves black borders (77 to 80 percent of the eye image lit against 91 to 96).

It applies only with both eyes rendered every frame: AER and AFW rebuild one eye from the other and assume parallel cameras, so the option stands down under them.
The HUD panel, the aim laser and the menus are world quads and do not turn.
Open and headset-only: effects the game draws in screen space (water on the lens, damage and injection overlays) are centred 14 deg apart between the eyes, and what the game finds by the camera's direction was not tested.

**Scene-draw architecture (DR-5) - TWO-THREAD render command queue.** Session-4 model
(byte walk 2026-07-24) CORRECTED by session-5 live hooks: what session 4 called the
"frame root" (0x61D0F0) never runs in gameplay (pass-through hook: 0 entries / 70 s of
play); the per-frame render entry is the DRAIN. Full corrected map (all live-verified
2026-07-24 session 5, base that day 0x10380000):

| RVA | Role | Evidence |
|---|---|---|
| **0x61C8E0** | render-command **executor**: `void __thiscall`, zero stack args; command type id at `this+0xC`, virtual-calls per type. Call-site cluster in 84/86 draw stacks. | session-4 disasm-by-hand |
| **0x61CAE0** | **drain** - the per-frame render entry: entered EXACTLY once per Present (drain/s == presents/s == 517-525 live, 40 s soak), ~1.6 ms per call, on the render thread. SEH-frame prologue `55 8B EC 6A FF 68`, __thiscall, zero stack args. Sole caller: 0x61D21E (pump loop). | live pass-through hook heartbeat |
| **0x61D1D0** | render-thread **pump loop** (thread main): frameless `push esi` prologue (session 4's CC-55-8B-EC prologue walk overshot it), registers `GetCurrentThreadId()` into `[RVA 0x13784E4]` (live: held the render tid), then loops `WaitForSingleObject(INFINITE)` -> drain -> `SetEvent`. Entered ONCE - hooks on anything above the drain never fire per frame. | byte walk + import resolution + live tid global |
| **0x61D0F0** | render **flush/join** (not a frame function): stamps `[mgr+0x58]=1`, waits; `[queue+0x58] != 0` is the PUMP EXIT flag. 0 entries during menu + gameplay. | live hook, 0 entries |
| **0x585AC0** | **game-thread frame SUBMIT/KICK - hand-off only, NOT the reentry seam** (see session-6 refutation below). `ret 0xC` literal (`C2 0C 00`; 3 stack args; arg1 = FVector* camera loc, arg2 = FRotator* - CONFIRMED session 6: 3 dwords copied to block +0x14/+0x18/+0x1C, arg3 = viewport/scene object with +0x378/+0x3DC reads). ECX dead at entry (`push ecx` is stack alloc; first ECX use loads arg3). Head spin-waits on frame-number globals `[0x13AF7E8]`/`[0x13AF7F8]` vs a TLS frame id. Stores camera loc into `[0x13865B0..]` (3 floats) and the submitted-frame block `[0x13AF7E8..]` (frame/owner dword, float3 loc at +4, int3 rot at +0x14), TryEnter/LeaveCriticalSection on the two buffer objects held in globals `[0x13A5FBC]`/`[0x13A5FC0]` (CS at obj+4), then `SetEvent([[0x13566C4]]+4)` at 0x585C62 (event object vtable-checked against RVA 0xE2D584; handle at obj+4). Prologue `55 8B EC 51 64 A1 2C 00 00 00`. In GAMEPLAY it fires exactly 1:1 with presents from one call site (ret RVA 0x4CDD8A, inside the scene build); during save-LOAD from ret 0x4CC6C8 (a second, load-path build); at the static main menu it fires ZERO times (menu present path not via this submit). | disk-image capstone disasm + live submit hook (session 6) |
| **0x4CCE70** | **game-thread scene BUILD root - THE SequentialReentry seam.** Builds the render command queue (CalcView runs EXACTLY once inside every call - live: calcview-in == build/s == presents/s) and at its tail (site 0x4CDD85, gated on render-thread obj `[0x13566CC]` non-null and queue ring `this+0x118 != this+0x11C`) calls the submit. Aligned-stack MSVC prologue `53 8B DC 83 EC 08 83 E4 F0` (push ebx; mov ebx,esp; and esp,-16 - NOT 55 8B EC: the 55-8B-EC backwards scan lands on a DECOY SEH function at 0x4CCD20 ("MyCheckpointData" scope); the real boundary is the 11-byte CC run ending 0x4CCE6F), then an SEH frame. `ret 0x10` = 4 stack args; ECX = live `this` (stored to [ebp-0x80]; the queue-ring object), stack arg1 -> edi (+0x48 read at tail). Static call sites 0x4CA9A4 / 0x4D2F68; live gameplay caller ret RVA 0x850EF0. ~50-80 us pass-through. | live submit-hook caller RVA -> disk-image capstone walk -> live build hook (session 6) |
| 0x583FDB | job-system WORKER completion SetEvent (3 worker threads, ReleaseSemaphore wake + job virtual call). Not a stereo seam. | sampler + byte walk |

Thread topology (live): game thread runs CalcView (~2 calls/frame, 1030-1170/s) and the
submit; render thread (distinct tid every boot) runs pump -> drain -> Present
(presents/s == drain/s; Present is issued inside the drain). CalcView-inside-drain = 0
over the whole soak: **camera sampling is entirely upstream on the game thread.**
Unfocused, presenting stops but the pump spins ~3000/s.

**Drain re-entry REFUTED (the decisive DR-5 negative):** a second drain call from the
detour (SEH-guarded pulse) faults 0xC0000005 at **0x61CB13** (drain+0x33) - the queue is
consumed/swapped and re-draining dereferences dead state. The poison latch caught it and
the hook stayed pass-through, but the pump's event protocol wedged afterward (game hung
- kill it; this is why the double-call probe is a PULSE, not a soak, and why the drain
is not the seam). Session-5's "submit fires ~3.7x per present at the menu" kick-sample
figure did NOT reproduce in session 6: at the static main menu the hooked submit fires
ZERO times (the sampler likely caught a transient boot/attract state); in gameplay it is
exactly 1:1 with presents.

**Submit re-entry REFUTED, build re-entry PROVEN (2026-07-24 session 6, all
flat-verified).** Double-calling the SUBMIT with a yawed rot copy is ABSORBED: thousands
of doubled submits (pulse + continuous), zero faults, but presents never doubled and the
yawed camera never rendered (all continuous-window screenshots at the 0.33 noise floor).
The view data the renderer consumes is baked into the command queue during the BUILD -
the submit's camera-global stores do not feed the already-built queue (consistent with
DR-3: view-proj rides in per-draw VS b0). The caller's own locals are what the submit
receives (call site pushes `lea [ebp-0x6C]/[ebp-0x7C]`).

**Double-calling the BUILD (0x4CCE70) is the SequentialReentry primitive, proven
end-to-end:**
- Pulse: second call does real work (call2 ~1.9-2.3 ms vs ~50-80 us pass-through),
  re-submits (submitsD=1), an extra present lands DURING the second call (engine's own
  buffer sync paces it), and CalcView re-enters once (the CalcViewDetour second-pass
  applied the yaw). No fault, no wedge - unlike the drain, the build tolerates immediate
  re-entry (it spin-waits in the submit head until the render thread consumed frame 1).
- Continuous (`reentry on`, yaw 30): build 225/s, every call doubled, submit 450/s ==
  presents 450/s - EXACTLY two engine-paced presents per game frame; game tick halves
  (CalcView-out 1050 -> 460/s: real-time delta grows, UE2 delta-time absorbs it).
  Screenshots show the world yawed 30 deg (stairs swing left, off-screen burning wreck
  enters frame; img-diff mean 7.7-7.9 vs 0.33 noise floor). `reentry off` recovers to
  1:1 instantly. Stability: ~3.5 min continuous clean (no faults, no visual drift
  across captures), then ONE hang (~124k doubled frames in; game thread stopped, kill
  required); a second hang followed ~1 min into the first stereo run.

**`-onethread` is a NO-OP - session-6's "native single-threaded mode" was a
measurement artifact (session-7 correction, live-proven).** The string "onethread"
does not exist in the image in any casing or encoding - the remaster never parses
it. Session 6's verification hexdumped `[0x13566C4]`/`[0x13566CC]` at the MAIN MENU,
where they are ALWAYS zero: the pump kick event + render-thread object globals are
created at first WORLD LOAD, in every mode (live session 7: mode flips 1T -> MT at
the save load with the arg on the command line; the pump thread runs from boot -
96 s of CPU on the drain thread with `-onethread` present; the 18:16 crash dump has
the pump thread with the arg live). The fps difference (630-710 vs ~530) was scene/
timing coincidence. The REAL single-threaded switch is the hw-thread quotient poke
below (`reentry 1t on`).

**The "onethread stereo crash" was a THREADED-mode crash - session-7 minidump
forensics (all three 2026-07-24 evening dumps, hand-parsed MiniDumpNormal: exception
context + thread stacks + module list, cross-checked against a capstone disk disasm
of the drain head).** The findings, each register-verified:
- **Drain head decode (0x61CAE0..)**: after `EnterCriticalSection([this+8]+4)` the
  drain loads ESI = `[this+0xC]` (drain+0x30) - the SUBMITTED-FRAME CONTEXT slot -
  then dereferences `[ESI+0x40]` at drain+0x33 (the frame's viewport object; a
  virtual call through its vtable +0xEC follows, then +0x80..+0x98 viewport params
  are copied out). With the slot EMPTY (no submitted frame pending) ESI == 0 and the
  read faults at addr 0x40. That is the entire crash: **a drain entered with
  `[this+0xC]` NULL.**
- **Both drain+0x33 specimens (18:05:54 and 18:16:19) fault on the render PUMP
  thread** (shallow dedicated stack: BaseThreadInitThunk -> pump loop -> drain, ret
  0x61D21E, EBX=ECX=this, ESI=0). The 18:16 process ("the onethread stereo run") had
  a live pump thread, its game thread parked in the known deadlock wait INSIDE a
  hooked build (BuildDetour frames on its stack, stereo active), and the watchdog
  thread's stack carries kick_engine_event frames: the classic sequence is deadlock
  -> pump woken into consumed state (wdkick or the desynced protocol's stray kick)
  -> drain walks the empty slot -> crash.
- The 18:11:16 dump is the recorded `[0x1375BD4]`-poke dead end: game-thread fault
  at exe+0x741D7F in a load-path callstack (0x4CB40A/0x4CCB19/0x4D4821...), exactly
  as logged live.
- **Consequence: the drain null-deref is a threaded-mode empty-wake defect** (same
  state as session-5's forced re-drain pulse, which faulted at the same +0x33); no
  crash has ever been observed with the renderer actually inline.

**Flush-point decision chain FULLY DECODED (0x61D260, session 7) - and the real
single-threaded switch found.** Per flush call, after copying arg1 (the scene
object) to `[mgr+0xC]` and arg2's 16 dwords to `[mgr+0x10..0x4C]`, the chain picks
`threaded` (eax) as follows - every veto selects INLINE, only the final quotient can
select threaded:
1. `[0x1375BD4] != 0` -> inline (the 500-ref GIsEditor-class global; dead end).
2. `[[scene+0x3DC]]+0x4C == 0` -> inline (per-client "use render thread" bool; live:
   scene vtable RVA 0xE1846C, client object vtable RVA 0xE127CC, value 1 - the
   documented alternative poke, unused).
3. Scene-state vetoes: `+0x13C`/`+0x14C` pair, `+0x68`, `+0x64`, flag bit 0x20000 in
   `+0x114`, `+0x110 != 5` -> inline.
4. **`[0x11B69FC] / [0x11B7A00] > 1` -> threaded** (live: 12 / 1 - hardware threads
   vs divisor; patterns.h `kNumHwThreadsRva`/`kThreadDivisorRva`). The pair is
   written once at startup (~0x756ED2 / ~0x6F26E0) and consumed by SEVEN inlined
   copies of this exact test (0x43BD90, 0x4D0E24, 0x58413B, 0x604641, 0x61D1AC,
   0x61D33B = this flush, 0x7814F6) + a cmp-1 at ~0x6F26EE - a tight single-purpose
   family, nothing like the GIsEditor global.
Then `[mgr+0x50] = threaded`, `[mgr+0x54] = 1`; INLINE branch = `drain(ECX=mgr)`
directly on the game thread (drain call ret 0x61D367); THREADED branch = the
queue = `[mgr+4]` flag-then-INFINITE-wait protocol (the 0x61D38E deadlock wait
lives here). The pump-loop entry 0x61D1D0 is a VIRTUAL (mgr vtable 0xE1CF14 slot) -
no simple boot-time creation site to intercept.

**`reentry 1t on` - the live single-threading switch (session 7, flat-proven).**
Pokes `[kNumHwThreadsRva]` 12 -> 1 (saved/restored by `1t off`): every subsequent
flush takes the inline branch. Live effects, all observed: heartbeat `mode=1T`,
beatTid == calcTid (drain on the game thread), drain caller ret flips to 0x61D367,
presents continue (~413/s mono vs ~530 threaded, ~20% cost), and the SUBMIT stops
firing entirely in mono (the inline drain consumes the ring before the submit
call-site gate, so no camera hand-off, no pump kicks, pump sleeps forever). The
poke must follow the drain-guard install (the `1t` command does both, in order):
any pump wake after the flip finds `[mgr+0xC]` already consumed - exactly the
drain+0x33 state - and the guard skips it. STEREO ON TOP (flat, session 7):
225 pairs/s = 450 presents/s all on the game thread, submits fire nested-in-build,
guardskips 0, eye-offset img-diff 2.03 vs 0.33 floor, consecutive captures
phase-consistent (0.43), 5-min stationary soak + 10-min synthetic play soak clean
- faster AND structurally deadlock-free where threaded stereo survived 16 s-3.5 min.

**1t LOAD HAZARD (session 7, 19:54 crash - do not arm 1t across a level load).**
With the numerator poked to 1 AND stereo armed at the MAIN MENU, clicking CONTINUE
crashed ~7 s into the save load: 0xC0000005 in ntdll (EnterCriticalSection, ECX=8 -
null/dead CS) on an engine LOADER thread (FThread trampoline 0x94DF2E; load-path
frames 0x4D01F6/0x53DE8B/0x3A09ED/0x488219/0x467DFF; ZERO bioshockvr frames on the
stack). Control experiment from the same evening: an 18:58 CONTINUE load with
stereo armed but the numerator UNTOUCHED survived - so the load fragility comes
from the hw-thread global's OTHER consumers (the quotient family includes
load-path site 0x4D0E24), same dead-end class as the GIsEditor poke but confined
to loads. In-map gameplay with the poke is soak-proven fine (BioShock levels are
discrete; no mid-map streaming transitions observed). Mitigations shipped: `1t on`
refuses while the pump globals are still null (menu = the next thing is a load),
its ON log warns to `1t off` before any save load / level transition, and pass 2
doubles ONLY builds arriving from the gameplay caller (kSceneBuildGameplayRetRva
0x850EF0) so no doubling can ever run inside a load path. STRUCTURAL FIX SHIPPED (session 8 -
see below); the poke is retained as `reentry 1tpoke` (NOT load-safe, kept
as a fallback/diagnostic only).

**Structural 1t SHIPPED and the LOAD HAZARD CLOSED (session 8) - the
flush-point hook.** The flush-point (0x61D260) is now MinHooked; the detour
`FlushPointDetour` reproduces the byte-confirmed INLINE branch itself and the
hw-thread numerator is never touched, so the quotient family's load-path
consumers (0x4D0E24 etc.) always see the true core count. Full disk disasm
(capstone, 2026-07-24 session 8) confirmed the branch exactly:
- prologue `55 8B EC 51 8B 4D 0C` (push ebp; mov ebp,esp; push ecx; mov
  ecx,[ebp+0xC]=arg2), then `mov eax,[ebp+8]=arg1`, `mov esi,[0x1356590]`=mgr;
- `[mgr+0xC]=arg1`; sixteen `mov` pairs copy arg2's 16 dwords to
  `[mgr+0x10..0x4C]`;
- the decision chain writes eax (0=inline); `[mgr+0x50]=eax`, `[mgr+0x54]=1`;
- `test eax,eax; jne threaded`: inline path is `mov ecx,esi; call 0x61CAE0`
  (drain, ret site 0x61D367) then the epilogue `pop esi; mov esp,ebp; pop
  ebp; ret 8` - NOTHING after the drain, so forcing inline drops no work;
- the threaded path (eax!=0) is `mov esi,[esi+4]`=queue then the racy
  flag-then-INFINITE-wait at 0x61D371/0x61D38E (the deadlock site).
The detour: when `g_forceInline` is armed and `mgr=[0x1356590]` is non-null,
it does exactly the inline block above (`[mgr+0xC]=scene`; copy 16 dwords;
`[mgr+0x50]=0`; `[mgr+0x54]=1`; call the drain THROUGH its hooked target
address so the empty-slot guard + telemetry stay in the path) and returns;
mgr null (pre-world) or a fault falls through to / disarms cleanly (SEH,
poison on fault). Constants: patterns.h `kFlushPointRva`,
`kFlushPointPrologue`, `kMgr{SceneSlot,ViewGroup,ThreadedFlag,FlushSeen}Offset`.
Expected + confirmed: the drain's heartbeat caller RVA reads inside
bioshockvr.dll (the detour's call site) instead of 0x61D367 - not a bug.

**Load-crossing soak - PASSED, hazard closed (session 8, flat).** With
`reentry 1t on` (hook) and `reentry stereo on` armed, ALL of these ran clean,
zero crashes / zero new dumps / guardskips 0 throughout: (1) in-game save
load via LOAD; (2) quit-to-main-menu teardown (a full level unload - camera
returns to the attract cam); (3) new-game load (Bink intro -> in-water
intro); (4) the bathysphere DESCENT into Rapture (a real multi-map streaming
transition - loc crossed +75000 UU with 1t forced the whole way); stereo
re-engaged on arrival. The session-7 poke crashed a loader thread on step 1;
the hook survives every transition because the numerator global is untouched.
Because of this, `reentry 1t on` (hook mode) no longer refuses at the menu -
pre-world arming is inert (the detour falls through while mgr is null) and
menu arming is proven. The menu refusal + off-before-load warnings now live
only on `reentry 1tpoke` (the legacy poke).

**Stereo performance envelope (session 8, focused flat):** lighthouse spawn
225 pairs/s; Welcome-to-Rapture arrival (heavier indoor geometry) ~81 pairs/s
= 162 presents/s sustained (79-83 typ, one transient dip to 62), eye-offset
img-diff 6.5 vs a 0.28 phase-consistent floor. Both scenes clear M4's 72
pairs/s (144 presents/s) target. A dedicated COMBAT profile is still open
(needs a combat save; queued).

**One-toggle "VR stereo" (session 8).** `vrstereo on|off` (top-level command,
`reentry vrstereo ...`, and the overlay "VR stereo" checkbox) sequences
structural 1t -> `vr::set_camera_mode(true)` -> stereo on, reversing on off;
sticky across loads (nothing disarms on a transition; the pass-2
gameplay-caller gate idles doubling through load-path builds and stereo
re-engages when gameplay builds resume). The overlay checkbox posts a
request that the game thread applies from `note_calcview`, OUTSIDE any hooked
call (MinHook installs must not run mid-build/mid-drain). Flat-verified: one
`vrstereo on` at the MAIN MENU armed all three (log: `VRSTEREO READY`), a
CONTINUE-load carried straight into Rapture with stereo doubling live and no
re-arm, and `vrstereo off` restored mode=MT / build==presents / drain back on
the render thread.

**Session-7 fixes (scenedraw.cpp / patterns.h):** (1) `render_is_threaded()`
mirrors the chain's static config (pump infra exists AND editor global clear AND
quotient > 1) - `reentry stereo on` REFUSES a threaded substrate (`reentry stereo
force` overrides), heartbeat/status/overlay carry `mode=MT|1T`; (2) DrainDetour
(auto-installed by both `stereo on` and `1t on`) SKIPS any drain entered with
`[this+0xC] == 0` (`kQueueFrameCtxOffset`) - a null slot can never be drained, so
the skip is universally safe; skips get their own `guardskips` counter. In threaded
mode the null check races the producer (a skip can eat an auto-reset wake =
possible stall, strictly better than the crash); inline it is same-thread exact.

**Dead ends recorded (do not retry):** (1) `[0x1375BD4]`, the first check in the
flush-point's threaded-vs-inline chain, is NOT a render toggle - it has 500+ code
references engine-wide (a GIsEditor/commandlet-class mode global); poking it to 1
mid-run crashed the next level load at 0x741D7F. (2) Watchdog EVENT RE-KICKS on a
detected deadlock: detection (game thread depth>0 + builds/presents frozen 300 ms) is
reliable, but SetEvent-ing the engine's own events resumed threads into desynced
queue state and crashed the drain (threaded-mode live test) - the watchdog is now
detect-and-log by default (`reentry wdkick on` re-arms kicks for experiments only).

**A load that looks like a deadlock (`stereo_rearm.h`).**
A level load freezes builds and presents inside a hooked call too, so after 1.2 s the watchdog turns stereo off, and it turns it back on once frames keep coming.
Where the game thread is says nothing about that: Present waits for the headset inside a hooked call, so at 7 fps, the rate with the headset off, the thread was inside in 94 % of the samples (simulator).
Five samples that saw a new build or present are the proof, however far apart they come, and the game thread turns stereo back on at the start of its next build.

**Render-done wait decoded (the deadlock site, session 6 late).** The game-thread wait
where every hang strands is at 0x61D38E, inside a "kick render and wait" flush-point
function (~0x61D340 area, `ret 8`) called from build site 0x4CDCD7: it stamps
`[mgr+0x50]` = multithreaded?, `[mgr+0x54]` = 1, and EITHER calls the drain (0x61CAE0)
INLINE on the game thread (single-threaded render mode - a potential stereo escape
hatch: no cross-thread protocol at all) OR takes queue = `[mgr+4]` and does the
classic racy pair: `if ([queue+8] == 0) WaitForSingleObject([queue+0x10]+4, INFINITE)`
then clears the flag - the event object is the same vtable-0xE2D584 class as the
submit's kick event, `[queue+0xC]` holds a second event. INFINITE + auto-reset +
flag-check-then-wait = event theft under two frames per tick. All three observed
hangs: game thread parked exactly here while the render thread waits inside the drain
at +0x30. Fix candidates (next session): MinHook THIS function when stereo is on and
replace the wait with a bounded flag-repoll; or a watchdog thread that detects the
double-wait state and SetEvents `[queue+0x10]+4`; or force the single-threaded inline
path during stereo.

**Frame-pacing protocol decoded; start-state gating falsified (same day, later).** The
submitted-frame block holds TWO frame-id dwords - `[0x13AF7E8]` and `[0x13AF7F8]`
(+0x10), one per double-buffered frame slot - whose HIGH BIT is the completion flag
(live dump in steady state: `0x8000043B` / `0x8000043C`, consecutive frame numbers,
both consumed; loc floats at +4, rot ints at +0x14 of the same block mirror the live
camera exactly). The submit head's `jg` guards are SIGNED compares, so a set high bit
(negative value) never triggers the engine's wait; the wait path's `-1` compare is an
init sentinel only (a first-guess wait-for-minus-one poll never released and throttled
the game to its 20 ms timeout - 48 fps - before this was understood). The queue
object's `+0x118/+0x11C` are ring POINTERS (unequal even at idle - the submit
call-site gate reads as "commands written", not empty; polling equality also throttles
to 48 fps), while `+0x128/+0x12C` are twin seg counters (equal at idle). scenedraw's
pass-2 gate now polls frame-id bits + counter equality (bounded 20 ms, skip on
timeout) - full doubled throughput (~260 pairs/s = 520 presents/s) and a graceful
unfocused degrade, but it does NOT prevent the deadlock above: the race lives inside
the concurrent produce/consume window of the second frame, not in a dirty start
state (live-falsified twice). Constants: patterns.h `kFrameIdPairRva`,
`kFrameIdSecondOffset`, `kQueueSegProdOffset`, `kQueueSegConsOffset`.
- Phase note: PrintWindow captures consistently caught the SECOND (yawed) present of
  each pair - the pair's present order appears deterministic, which is promising for
  per-present eye attribution in the per-eye split.

**DR-5 probe tooling (sessions 5-6):** `game/bioshock1r/scenedraw.{h,cpp}`, all
command-gated via the seam (`reentry hook [build|submit|drain|flush]|stereo on|off|
unhook|on|off|pulse|yaw <deg>|dump <n>|arg3 <hex|off>|latchclear on|off|reset|status|
kick on|off|calcstack`; default hook target = build; `stereo on` = the M4 rung-2 L/R
double-render with eye-tagged capture, see ARCHITECTURE decision log). 1 Hz heartbeat: build/submit/drain/flush
entries/s, submit-nested-in-build count, presents/s, CalcView in/out (tid-attributed),
call durations, beat/calc tids, distinct caller RVAs. `dump <n>` logs per-submit-call
arg telemetry (loc/rot raw+degrees, arg3 ptr + vtable RVA, presents-delta). Second
original calls SEH-guarded (C++ throws pass through) with a poison latch; the submit
slot doubles with COPIED loc/rot args (yaw on the copy), the build slot passes original
args through and yaws via CalcViewDetour's second-pass path. `kick` = process-wide
SetEvent-caller sampler; `calcstack` = one-shot game-thread stack scan (script-VM frames
0x679067/0x67AF88 dominate; upstream candidates 0x491C86/0x7327DA/0x55A4A2).

**xr-frame-per-pair pacing (session 7 polish, after the first in-headset stereo
test - flat-regression-clean, headset verdict pending).** First-test user report:
stereo correct and world scale good, but "eyes feel weird" on head movement. Root
cause: the SR pipeline runs the full xrWaitFrame/Begin/LocateViews/EndFrame cycle on
EVERY Present, so the two presents of one L/R pair got predictedDisplayTimes about
one compositor period apart and located their eye poses at those two different times,
while both eye images were rendered from ONE game-thread head sample - so the
compositor reprojected the pair with mismatched poses (motion-dependent shear), and
the second blocking wait halved the game tick. Fix (`core/vr/openxr_runtime.cpp`,
`g_srPairPacing`, default ON, overlay checkbox "SR pair pacing"): a LEFT-tagged
present captures its eye and RETURNS with the XR frame held open (`g_srPairOpen`,
skips submit/end and the next present's waitFrame/begin/locate); the RIGHT-tagged
present completes the same frame, submitting BOTH eyes with poses from the pair's
single locate. One waitFrame, one locate, one prediction per game tick - consistent
pose pair and the game tick is no longer double-waited. Robustness: the completing
present falls through to normal single-present submission if the pair is broken
(mode boundary, stereo toggled mid-pair); `g_srPairOpen` clears on teardown; the tag
ring's existing depth>2 resync still covers skew. Telemetry: overlay `pairs`/`aborts`
counters. Flat regression clean (231 pairs/s, no dumps, recovery clean); the actual
comfort improvement is an in-headset judgment (queued for the user).

**HUD fingerprint (partial):** menu frames are pure gameswf - only SetRT ping-pong
between T0-like LDR targets and NO depth-tested draws; in-game HUD draws land on the
LDR target after the scene passes with no DSV bound. Good enough to segregate scene vs
HUD for M9; exact shader/SRV fingerprint deferred until the HUD-capture milestone.

## Foreground scene FOV (session 13, 2026-07-26 - the camera-coupled rig term)

**The renderer draws the first-person rig as a separate FOREGROUND scene with a
fixed projection, and that is the whole "camera-coupled rig term" of session
12 part 4.** Evidence chain, all reproducible flat:

- **2-shot discriminator**: hand world-parked via bones (`vrhands simpose`),
  camera untouched, `gfov 100` vs `gfov 137`: the world rescales, the rendered
  gun HOLDS its screen position/size. The rig is not projected with the world's
  projection.
- **Frame-dump proof** (`dumpframe full` at gfov 110 vs 137, draws classified
  by which cb0 floats respond): world draws carry proj scale m00 = 1/tan(w/2)
  exactly (0.7002 -> 0.3939) plus a screen-ray helper block at floats 12-14 of
  the form (2*tanH, 0, -tanH); the VIEWMODEL draws (the first draws of the main
  pass - index counts 7704/14595/26178 at the wall save, repeated per light
  pass) carry the same structures with CONSTANT values tanH 0.7698 / tanV
  0.4330 at BOTH world FOVs. Those decode exactly as a **60-deg 4:3 spec**:
  tanV = tan(30)*3/4, tanH = tanV*16/9 = tan(30)*4/3. Implied 16:9 horizontal
  FOV 75.2 deg.
- **Geometry of the defect**: the rig is placed by the real view transform
  (world-correct orientation) but projected through the narrow lens, so a
  world-fixed hand at view angle theta renders at atan(k*tan(theta)), k =
  tan(worldFov/2)/0.7698 (~2.1 at option 117). Camera == rig anchor in flat
  play, so theta ~ 0 and nothing shows; under HMD head-look theta = the head
  offset and the position over-pans 10-20 deg. Also explains the oversized gun
  (narrow FOV renders larger) and "FOV slider does not rescale the hands".
- **Script-side names** (BakedScripts name tables): `Engine.Controller.
  ForegroundFovAngle`, `Engine.PlayerController.DefaultForegroundFOV`,
  `ShockGame.PlayerWeapon.ZoomedForegroundFOVAngle`, FadeFOV actions with
  Start/StopForegroundFOV.
- **Dead end, recorded so nobody re-walks it**: the view PAWN (AShockPlayer)
  carries a foreground-FOV property group at +0x550 (60.0 default) / +0x554
  (36.0, zoom spec?) / **+0x558** (lerped current - the engine steers it back
  to 60 within ~2-3 s of a poke). A one-shot poke of +0x558 appeared to
  rescale the gun, but HOLDING it at another value per frame (write in the
  CalcView detour, 1700 Hz) changed NOTHING in the render - dump-proven: the
  vm draws kept tanH 0.7698 while +0x558 held 101.5. The renderer's
  foreground constants are built elsewhere; the pawn property is upstream
  script state only. (The world option int, by contrast, IS consumed per
  frame.)
- **The foreground VIEW is not the world view either** (matrix decode of the
  vm draws' cb0 across a simhead series): the rig transform maps COMPONENT
  space directly to clip; its eye sits ~32 UU behind the rig origin at a
  roughly FIXED point in ACTOR space while its ORIENTATION follows the render
  camera, and the whole thing carries the engine's idle hand sway (~+-3 deg,
  time-varying). Composite effect: self-consistent at view center (anchor
  renders within 0.5 deg of world-correct at head 0), but under camera-vs-
  actor split the rear-pivot lever translates the rig laterally: ~14 deg of
  anchor error at 30 deg head-yaw, plus a standing ~10 deg vertical lift at
  rest (the authored "raised toward the eye" composition).
- **The fix that works (bones.cpp "render lock", session 13 final)**: an
  ANALYTIC model of the foreground transform - rows x/y/w of [R | -R*E]
  scaled by (1/tanH_fg, 1/tanV_fg, 1) - solved as a 3x3 so the anchor lands
  on the world-correct pixel (natural fg depth kept, so size/perspective are
  untouched). R = (actor-inverse x camera) rotation in the rig's component
  frame composed with a constant composition bias (+1.7 yaw / +1.1 pitch
  deg); E = (-32.1, -5.6, -0.9) component UU (mean of 12 dump-recovered
  values, spread +-0.5). The correction is applied at **GAIN 0.5**: with the
  drive writing bones every frame the engine switches rig sections to a
  rigid path whose per-section matrices REBUILD from the driven bones, so a
  bone move lands on screen roughly TWICE - flat-measured (gain 1.0 turned a
  14-deg cancel into ~25 deg of effect; 0.5 holds the anchor within 2-4 deg
  of world-true through +-30 yaw / +-20 pitch simhead sweeps). Two modes:
  `vrbones lock abs` (default - anchor to the TRUE world position, which
  also drops the authored raised/too-close composition onto the real
  controller spot) and `lock diff` (cancel only the head-split term, keep
  the authored composition); `lockgain` tunes the feedback compensation.
- **Residual floor**: the hand sway wobbles the fg view +-1.7 deg and the
  narrow lens amplifies screen error by k = tan(worldFov/2)/0.7698 (~2.1), so
  the rig breathes ~+-3.5 deg - the same liveliness vanilla shows. To go
  lower, kill the sway at its source (the UpdateHandValues bob parameters) -
  queued, not done.
- **Capture dead-ends, recorded so nobody re-walks them**: frame_inspector
  gained a generic cb watch (Map/Unmap hook - CPU-side, free per-frame
  capture of any fingerprinted constant buffer), and it works mechanically -
  but captured vm matrices CANNOT feed the solve: (a) with the drive live the
  per-section matrices embed the very bones we write (solving against them is
  a feedback loop - it settles at a wrong fixed point or oscillates); (b) the
  832/1088-byte cb tiers and the 480x270 postprocess pass carry the SAME
  f12 fingerprint with foreign transform content. The watch stays in core as
  a diagnostic instrument.

### Session 14 (2026-07-27) - the depth constraint: size, stereo depth, parallax world-correct

- **The fg eye RIDES THE CAMERA, translation included** - settled by dump:
  drive on, lock off, `offset 0 30 0` (render-camera-only translation) moved
  the matrix-recovered eye by (-0.3, +29.7, +0.9) - the full offset. The
  session-13 model's actor-anchored E could never produce the measured 1.35x
  parallax over-response; a camera-riding eye produces it exactly. The model
  now composes eye = camComp + rotate(qd, pull-back), camComp = qaInv *
  (ctx.cam - actorLoc).
- **The matrix-recovered eye is SECTION-FRAME-RELATIVE; its absolute value is
  NOT recoverable from captures.** Solving rows*e = -translation per vm draw
  gives a=7704 -> (-66.4, -19.6, 9.5) and a=14595 -> (-51.6, -20.6, 21.9)
  with the drive OFF, and (-32.6, -3.8, -1.7) for a=7704 with the drive ON -
  each is e_true minus that section's own frozen frame offset. Session 13's
  E (-32.1, -5.6, -0.9) is the a=7704 drive-on value, i.e. ts-contaminated;
  with it the model's natural depth ran ~1.63x the real one (49.5 vs ~30 at
  the parked pose). kFgEyeComp stays recorded for its LATERAL components
  only (statics the abs solve absorbs).
- **The TRUE pull-back, physically calibrated: kFgEyeFwdBehindCam = 13.0 UU
  (rendered fg depth = df + 13, df = target forward distance from the
  camera).** Three independent instruments agree: camera-offset parallax
  (lock off, 10 UU offset moved the gun 420 px through the 0.7698 lens ->
  w 29.9 at df 17.4 -> P 12.5); size ratio on hand-distance doubling (0.605
  at df 17.4->37.4 -> P 13.2); the user's perceived ~28 cm at a ~35 cm hand
  -> P 12.3.
- **The depth constraint (the session-14 fix, bones.cpp)**: the render-lock
  third solve equation is now w* = k*df, k = tan(worldFov/2)/tan(fg 30 deg)
  = tanH * kFgInvTanH (~2.12 at option 117, ~3.30 at 137), built on the
  physically-scaled eye. Apparent size, stereo disparity, and translation
  parallax are the same (1/w)*k geometry, so the one constraint fixes all
  three. The correction returns split lateral/depth (along the fg forward)
  with separate refusal caps (30 / 120 UU) and separate gains.
- **Session 13's "rebake doubling" DECOMPOSED**: the gain-1.0 overshoot
  (14-deg cancel -> ~25 deg effect, 1.79x) = model depth-scale error (1.63)
  x true rigid-path rebake (~1.1). With the model scale corrected, both axes
  run gain ~1/1.1: `vrbones lockgain 0.9` (lateral) + `lockdgain 0.9`
  (depth), both live knobs and overlay sliders.
- **Flat-stereo acceptance (vrstereo on throughout; baselines replicated
  first on the same harness)**: camera-offset parallax 420 px (1.23x world)
  -> 355 px vs 341 world-correct (1.04x); size-on-distance-doubling 0.605 ->
  0.465-0.470 vs 0.465 exact; fg depth band tolerates wSolve 142 (FOV 137 +
  hand 40 cm out - rig intact, the clamp fallback never fired); simhead
  +-30 yaw / +-20 pitch sweep stays glued (no regression vs g5); fire test
  57->55 with a fresh decal, dumps 8->8.
- **Instrument caveats, so nobody re-walks them**: (a) with the drive ON,
  `camrot` does NOT rotate the fg view (composite followed ~3 of 40 deg -
  the rigid path orients by the ACTOR/pawn view) while `simhead` DOES (~16
  of 20 deg pitch) - so camrot is not a head-look stand-in under the drive;
  simhead remains the valid one. (b) Window captures are eye-phase-locked
  (same stereo eye every shot - session 6's finding reconfirmed), so
  disparity cannot be measured from screenshots; size and offset-parallax
  carry the same (1/w)*k information. (c) With lock ABS live the gun sat
  pixel-identical across a shot series (the per-frame ndc re-pin), where
  lock-off series wobbled +-16 px - the vanilla sway may be partially
  absorbed by the lock now; not conclusively separated from a quiet sway
  phase. (d) Template-based pixel measures go multimodal when the gun's
  composition moves between builds - re-localize the gun (crop + look)
  before trusting any cross-build A/B.

### Session 15 (2026-07-27) - THE FOREGROUND FOV FIELD, and the dolly that guards it

**The strategy pivot (user's call): stop countering the fg pipeline from
outside - patch its inputs at the source.** Outcome: half of the pipeline
(the LENS) fell to a single field write; the other half (the fov-coupled eye
dolly) is located behaviorally but its source survives the night.

- **THE REAL FOREGROUND FOV: a float on the PLAYERCONTROLLER at +0x460
  (patterns.h kPcForegroundFovOffset), consumed by the renderer EVERY
  FRAME.** Found by float-sweeping the live PC (fsweep, new command) after
  every scan for the derived tan constants came up empty (they are computed
  per frame - zero disk hits, zero stable memory copies in any
  representation; the one 0.4330127 hit is the engine's trig lookup TABLE
  entry the computation itself samples). Live poke: the whole rig re-lenses
  THE SAME FRAME. Dump-proven: at the world-equivalent value every vm draw
  (576 tier AND the 832/1088 lighting tiers) joins the world's projection
  cluster - one field feeds all passes; the multi-builder risk never
  existed. The value is a 4:3 spec: world-match = 2*atan(tan(worldFov/2)*
  3/4) = 101.5 at option 117 - the exact number session 13 computed and
  held at the WRONG address (pawn+0x558, which is EYE HEIGHT - the
  session-11 identification was right and the session-13 property mapping
  wrong; the 60.0/36.0 there are stand/crouch eye heights).
- **Shipped as `vrfgfov on|off`** (camera.cpp): per-frame write of the
  world-equivalent spec from the live FOV option, post-tick so nothing
  fights it (a poke held for minutes; no lerp-back), with save/restore.
  Through it the rig renders with the world lens: correct internal
  perspective, the arm+sweater composition visible, size plausible - the
  telephoto-pasted-into-wide-angle ceiling of every bone-space counter is
  GONE while it is on.
- **The remaining defect: the fg eye DOLLIES BACK by a fov-coupled amount.**
  Measured by offset-parallax with the VANILLA rig (drive off): rendered
  depth = df + pull, pull ~13 UU at the 60-deg lens (matches session 14's
  calibration) and ~65 UU at the matched lens - a tan^2-like growth. The
  dolly preserves the authored framing under fov changes (that is WHY the
  lens field alone does not finish the job).
- **The dolly's source was NOT found tonight**: no stored 13/65/38.5-ish
  field on the PC; the promising 22.0 pair at PC+0x2FC/+0x300 and the 75.0
  at +0x45C poked inert (live + re-equip). Next instrument (built, unused):
  `fgstack` logs the cb writer's callstack - frames 0x7C3044 (uploader,
  from a shadow buffer at [obj+0x480]) <- 0x789D92/DF7 (commit) <-
  0x7661B3 <- 0x77DC1E <- 0x60ECCA <- per-section 0x3DBF7C/0x3EDCBF -
  disassembling the transform build upstream of the commit is the bounded
  session-16 route to the eye computation.
- **HARD CONSTRAINT, flat-proven: the dolly cannot be countered through
  BONES at the matched lens.** Pulling the anchor 65 UU toward the camera
  places the cluster behind the WORLD camera and the engine's visibility
  system culls the entire rig (blank hand). Session 14's counter only
  worked because the narrow lens demanded pushes AWAY from the camera.
  Corollary: the depth term must die at its source, or the lens must stay
  unmatched while bones push outward (the session-14 configuration).
- **Vanilla vs driven path render DIFFERENT pulls.** With the drive on at
  the matched lens the parked fist rendered huge (near), not 65-deep -
  the rigid rebake path's eye/translation behavior differs from the
  vanilla path's, and the session-15 lockpull calibration (65, vanilla)
  does not transfer. The drive-on pull at the matched lens is UNCALIBRATED;
  measuring it with the standard offset/size harness is session 16's first
  hour. Until then `vrfgfov` DEFAULTS OFF and the shipping behavior is
  byte-for-byte session 14's verified configuration (the matched-lens lock
  plumbing - live invTan scales, k=1 collapse, `vrbones lockpull` - is all
  in place behind the toggle).

### Session 16 (2026-07-27) - the drive-on pull calibrated SMALL; the matched lens ships ON

**The decision-hour measurement came out branch (a): the driven rigid path's
pull at the matched lens is +11.5 UU - not the vanilla path's 65.** Measured
at lock abs + lockpull 0 on the wall save (rendered depth = df + pull), by
two independent instruments that agreed within ~1 UU: offset-parallax (gun
shifted -202 px vs -343 world-correct at df 17.3 -> pull +12.0) and
size-on-distance (hand +20 UU: ratio 0.585 vs 0.465 -> pull +10.8). The
value sits near the stock-lens 13 (kFgEyeFwdBehindCam), far from the
vanilla-path 65: **the driven path's eye offset is NOT fov-coupled** - the
fov-coupled dolly session 15 measured belongs to the vanilla rig path only,
and it never applies to the rigid sections rebuilt from our driven bones.

- **Knob vs gain**: the applied depth correction lands at exactly
  dgain*solve - residuals at lockpull 11.5 measured +1.1-1.4 UU on both
  instruments = the 0.9 gain, no rebake amplification on this axis. The
  default knob is therefore 11.5/0.9 = **12.8** (lands 11.5 physical); if
  lockdgain changes, the effective pull moves with it.
- **THE PULL FRAME - found by the simhead sweep, the one discriminator the
  zero-split calibration cannot cover.** With eTrue rotated by the
  camera-delta quat (qd), the gun over-shifted the world under head-split by
  exactly pull*sin(split)*gain on BOTH axes (yaw+30: 194 px predicted, 194
  measured; pitch-20: 134 predicted, 137 measured). **The renderer's eye
  offset does NOT swing with the camera-vs-actor split** - the matched path
  now rotates the pull by the constant view bias only (identical at zero
  split, where the A/Bs calibrated it); the unmatched session-14 path keeps
  the qd rotation it was verified with. Post-fix sweep: gun world-glued
  within 2-17 px across +-30 yaw / +-20 pitch (gun template corrs .88-.96).
- **Clean-boot acceptance with shipping defaults** (vrfgfov ON, lockpull
  12.8), all under vrstereo: far-range offset parallax -156 px vs -159
  world-correct (0.98x); size ratio 0.475 (tight-template) / 0.489 (direct
  disc-width profile) vs 0.465 (1.02-1.05x); sweep world-glued as above;
  fire test 6 pulls, ammo 59->53, fresh wall decal, dumps 8->8; stereo
  heartbeat clean throughout (mode=1T, presents = 2x builds, guardskips 0).
- **Instrument findings (each cost real time tonight)**:
  1. The offset-parallax template instrument is INVALID at close range: at
     rendered ~17 UU a 10 UU lateral offset is a ~30-deg viewpoint change
     and the gun spans ~10 UU of depth, so per-feature shifts range
     270-456 px and NCC returns feature-dependent garbage (three templates:
     -172/-252/-260). Run the parallax A/B at the far parked pose
     (vrhands pos 40 0 0, rendered ~37 UU), where two templates agreed.
  2. Big mixed templates (gun+fist+background) false-match on SCALE (0.345
     vs the true 0.475 from a tight disc-only template, cross-checked by a
     dark-pixel disc-width profile at 0.489).
  3. The skin-tone fist blob is defeated by the wall save's teal lighting
     and finds the golden statue instead - localize by crop-and-look.
  4. `simhead` RECENTERS onto its first pose: establish zero with
     `simhead 0 0 0` FIRST, or the first sweep step measures nothing.
  5. With no aim pose source (no headset and no `vraim test`), fired bullets
     follow the center crosshair - the impact hides BEHIND the parked gun.
     Decal evidence needs `vraim test r <yaw>` to land in the open.
  6. The wall-save boot's A-press loop can leave the MAP screen open
     (A = zoom on that screen); verify the screen state by screenshot
     before any series (press B to close).
- **Behind-camera edge at the matched lens**: the corrected anchor sits at
  df - 11.5 UU from the camera, so a hand closer than ~11.5 UU (~23 cm real)
  puts the cluster behind the world camera and the engine culls the rig
  (session 15's constraint, now with an 11.5 threshold instead of 65). The
  wStar<4 refusal covers df<4; between ~4 and ~12 the rig may blank. Listed
  as an in-headset checklist probe.

### Session 16 part 2 (2026-07-27) - in-headset core verdict + the viewmodel-scale wall

**In-headset, same night: the core WORKS - the model follows the controller
with head-look fully decoupled (user: "fully working... amazing progress").**
Remaining user reports: the model reads far over life size (hand ~ head
size, weapon ~ torso+head), and a laser-vs-weapon lateral flip at large
right-aim angles (under investigation - see STATUS).

**VIEWMODEL SCALE: three levers probed flat the same night, all DEAD - the
factor needs render-path work.** *(SUPERSEDED IN PART, session 61 2026-08-14:
dead end 2's conclusion was confounded - that test still WROTE bone 43's `.s`
at its authored value. Excluding bones 43/44 from the scale-channel write
entirely leaves the attach path undisturbed and the cluster scales cleanly.
See "Session 61" below for the working lever; items 1 and 3 stand as
recorded.)*

1. **Cluster bone .s (hkQsTransform scale field)**: the SKINNED geometry
   scales correctly (fist halved at .s 0.5), but the ATTACHED WEAPON blows
   up to near-plane huge - the attach path decomposes an INVERSE-scale term
   out of the wrist chain. Monotonic with s (0.8 -> moderately oversized gun,
   0.5 -> drum chambers filling the screen).
2. **Same, with the attach helper (bone 43) kept at authored scale**: the
   IDENTICAL blowup - the attach math reads the chain (wrist 27 et al), not
   the attach bone's own scale field. Any scale anywhere in the chain is
   fatal to the attached weapon.
3. **Rig-actor DrawScale (+0x2AC via the dirty protocol) + drive positions
   pre-divided by s**: no blowup, anchor stays pinned (bone positions
   round-trip through the scale - written p renders at s*p), but the
   GEOMETRY is inert: gun width 240 -> 234 px at s=0.5 (2%, not 50%) and the
   fingers compress to half-spacing at full size. The fg rig path consumes
   actor DrawScale for bone translations but NOT for skin/attached-mesh
   size.

Untested in isolation: DrawScale on the WEAPON actor (its effect was masked
by the chain blowup in the combined test) - it could at best scale the gun,
never the hand. Next-session routes: disassemble the attach-matrix build
(AActor::AttachToBone 0x379EF0 / the per-section fg bake at 0x3DBF7C -
find where chain scale is consumed and where a clean scale can be injected),
or take size control in the vm_draw replay lane where we own the matrices.
The `vrhands scale` command stays as an honest not-yet message; no scale
knob ships.

**Harness note (cost a false alarm): with the Virtual Desktop / Quest menu
open the XR session drops FOCUSED -> VISIBLE, the runtime stops delivering
controller poses, and the drive receives an IDENTITY pose - the model parks
dead-center as if stuck.** Log signature: `xr: session state VISIBLE` +
hands target rot pinned to (0, camera-yaw, 0). Close the overlay and it
resumes. Also noted: `xr: sr tag ring skewed (depth 8) - cleared` repeats
while the session is VISIBLE/idle with presents at 0 - harmless in that
state, recovers on resume.

## Desktop present / mirror + hand attribution (M8 session 18, 2026-07-27)

**Why the session-17 screenshots were all the same eye phase - the desktop
present duty cycle is heavily skewed, not 50/50.** Under SequentialReentry
with pair pacing, the two presents of one stereo pair are separated only by
the time the game takes to BUILD the right-eye frame (~1-3 ms), while the
right-eye image then stays on the window through the whole next pair's
blocking xrWaitFrame (~8+ ms at 90 Hz, or the full inter-pair gap flat). A
DWM-sourced capture (PrintWindow/screenshot) samples the composed surface and
therefore lands on the SECOND eye of the pair with high probability - 12/12
same-phase shots is expected behavior, not evidence that alternation is gone.
The alternation is real (a 60 Hz recorder catches left-eye slices as flicker);
it is just not uniform. Session-8-era captures caught both phases because
pair pacing did not exist yet - the pair was split by a blocking wait.

**The mirror fix (M8b)** rides the same sr eye tags the capture uses: left
presents snapshot the backbuffer into a held texture (read-only), right
presents copy it back over the backbuffer AFTER the right eye's XR capture,
so the real Present always displays the left eye and the compositor feed is
untouched. It also runs on presents with no open XR frame (pace-guard skip,
session gone) since the game keeps presenting alternating eyes there. Flat
acceptance 2026-07-27: within-condition consecutive-shot img-diff 0.31-0.73
(the floor) for mirror on AND off - both phase-locked, as the duty cycle
predicts - while the cross-diff mirror-on vs mirror-off is 13.6-13.9 (the
full near-field eye offset at worldScale 100): the pin flips WHICH eye the
window shows. Counters: holds == blits exactly, one per pair.

**Grip-switch wrong-controller bug: root cause is attribution, not the game.**
The grips compose to the BUMPERS (LB/RB) in the M5 mapping, and a bumper
press switches the raised hand (LB -> plasmid, RB -> weapon) WITHOUT any
trigger event. `hands::active_hand()`'s auto latch learned only from the
composed triggers, so a grip switch left the latch (and with it the bone
drive and the laser) on the stale controller until the next trigger pull -
which also explains the reported self-correction after one shot. Fix: the
latch now learns from the composed bumpers too (bumpers checked first,
triggers second so a same-frame fire wins). Flat-proven on a clean boot:
after two right pulls the status reads auto(R); a single LB press flips it
to auto(L) with no trigger; RB flips it back. The fire-direction was never
wrong: the aim seams attribute weapon-vs-plasmid structurally (which C++
seam fired), so only the model/laser lagged.

**xrWaitFrame under an idle headset (VDXR observation, M8a).** When the
headset idles the session drops FOCUSED -> VISIBLE and per-present
xrWaitFrame starts blocking for seconds (flat window <1 fps, presents=0/s).
The pace guard skips the blocking wait once a session that HAS been FOCUSED
leaves that state; bring-up is exempt (SYNCHRONIZED -> VISIBLE -> FOCUSED
requires submitted frames to advance, so a naive not-FOCUSED gate would
deadlock session start), and a 5 s keepalive still paces one real frame in
case the runtime wants frames before re-granting FOCUSED. The keepalive's
block trips the reentry watchdog's detect-only log line - expected noise.
`xrWaitFrame` block durations now log when >1 s, so the first real headset
idle will tell us how VDXR actually behaves (event-driven recovery vs
keepalive-dependent).

## Session 28: two lenses, and the one the watch was reading

**This closes OPEN BUG 2 (yaw warping at non-16:9) and settles both lens laws.** Everything
below is measured, not derived: `dumpframe full` at 2750x2850 decoded by
`tools/decode-framedump.ps1` (which has always applied the structural zero-slot validation the
live watch did not), at two FOV options, on both SR eyes, plus a `vrfgfov on/off` A/B that
identifies the clusters by which one moves.

### 1. THE HEADLINE: a frame carries TWO perspective lenses, and off 16:9 they DIFFER

At 16:9 they coincide exactly, which is why every measurement from session 21 to session 27 saw
a single cluster and why every "law" derived from a single reading was a coin flip.

```
WORLD pass:      tanH = tan(option/2)          <- aspect-INDEPENDENT
                 tanV = tanH * (h/w)           <- vertical follows the window ("Vert+")

FOREGROUND pass: tanV = tan(fgFov/2) * 3/4     <- aspect-INDEPENDENT (the 4:3 spec)
                 tanH = tanV * (w/h)           <- horizontal follows the window ("Hor+")
```

The two conventions are exact opposites, and their ratio is `(16/9)*(h/w)` - 1.0 at 16:9,
1.7778 at 1:1, 1.8425 at 2750x2850.

Measured, 2750x2850 (aspect 0.964912), `decode-framedump.ps1` cluster output:

| option | vrfgfov | world cluster (draws) | fg cluster (draws) |
|---:|---|---|---|
| 100 | on | tanH **1.1918** tanV **1.2351** (154) | tanH 0.6468 tanV 0.6704 (24) |
| 100 | off | tanH **1.1918** tanV **1.2351** (138) | tanH 0.4178 tanV **0.4330** (24) |
| 130 | on | tanH **2.1445** tanV **2.2225** (163) | tanH 1.1640 tanV 1.2063 (24) |

Every number is exact: `tan(50) = 1.191754`, `1.191754 * 2850/2750 = 1.235090`,
`tan(65) = 2.144507`, `2.144507 * 2850/2750 = 2.222514`. The `vrfgfov off` row is the identifier
- **only the second cluster moved**, and it landed on `0.4330127`, the native foreground vertical
already hardcoded in `patterns.h`'s `kFgCbFingerprint[6]` (`tan(30)*3/4`). Both eye windows (q0
and q1) are identical, so this is not an eye-attribution artifact.

**So the world lens is what this project originally assumed, and what BioVRDev assume too.** The
submission formula in `openxr_runtime.cpp` (`halfV = atan(tan(halfH) * swapH/swapW)`) has been
correct at every aspect all along, and it was correct to revert all three session-27 rewrites.

### 2. THE BUG: the live watch was reading the foreground lens, and the claim followed it

`core/gfx/hud_capture.cpp` sampled the cb0 head of the **first** DSV-bound `DrawIndexed` of each
present interval whose VS b0 was >= 320 bytes. Three facts make that the viewmodel:

- the foreground draws are **the first draws of the main pass** (recorded since session 21);
- the foreground tier is **576 bytes** (`patterns.h` `kFgCbBytes`), which clears the 320 gate;
- the foreground block carries the screen-ray helper at the **same floats 12..18**, so the
  decode cannot tell it apart - and the two cross-checks the decode did run (`f[12]/2` against
  `-f[14]`, `-f[17]/2` against `f[18]`) are **intra-axis**: they confirm each triple is
  self-consistent and carry no information about which lens or which axis it belongs to. The
  three structural zero slots that *would* disambiguate (`f[13]`, `f[15]`, `f[16]`) were never
  tested, although the offline decoder has always tested them.

Consequences, in order:

1. `fov_mismatch()` compared the FOREGROUND tangent against `tan(option/2)`. Off 16:9 that ratio
   is 0.54, far outside the +-10% window, so **the verdict latched ON during normal gameplay**
   and stayed on - visible in the session-27 log as one `[hud] rendered-fov mismatch ON` line at
   03:50:56 and no `off` line for the rest of the session.
2. A latched `fovMm` with `g_cineStereo` (default true) routes the projection claim through the
   `fovMm && stereoCine` branch in `on_present_end`, which replaces the option-derived claim with
   **the live watch's tangent** - i.e. with the viewmodel frustum. That is the `src=live` on the
   session-27 submit line: `tanH=0.646840 tanV=0.670361 ... src=live swap=2750x2850`, over a
   world actually rendering `tanH=1.1918`. **A 1.842x under-claim of the submitted frustum.**
3. The compositor was therefore told the image spans +-32.9 deg horizontally when it spans
   +-50 deg. Everything reads magnified by 1.84x in tangent space, and every head rotation is
   mis-reprojected: a feature dead ahead at display time is displaced by
   `atan(k*tan(delta)) - delta`, several degrees at ordinary turn rates, snapping back the moment
   the head stops. **That is the warp.**

Why the observed signature is exactly this and nothing else:

- **FOV-slider independent** (the strongest constraint in the report): the error is
  `k = (16/9)*(h/w)`, which has no option term at all. Sweeping the slider changes the visible
  extent and never the distortion.
- **Aspect-gated**: at 16:9 the two lenses coincide, the verdict never latches, the claim stays
  `src=readback` and is correct. 1920x1080 is clean *by construction*.
- **Yaw-dominant, pitch clean**: the tangent error is uniform, but yaw excursions in play are far
  larger and faster than pitch, so the reprojection error is felt on yaw.
- **BioVRDev do not warp at the same 2750x2850**: they submit the option-derived claim and have
  no mismatch detector, so nothing ever substitutes the fg lens - and under the law above their
  claim is simply correct. The contradiction that made this look unexplainable was the clue.

Why the two session-27 eliminations, both honestly measured, could not catch it:

- **`src=live` was read as proof of correctness.** The reasoning was "live means derived from the
  measured rendered tangent, therefore it tracks the render by construction". The label was true;
  the lens it tracked was the wrong one. A source tag is not a correctness proof.
- **The pose audit is structurally blind.** It compares `projViews[0].pose.orientation` against
  `g_consumedHeadQuat`, and `g_consumedHeadQuat` is stamped inside `get_head_pose()` from the same
  `xrLocateSpace`/`xrLocateViews` generation the tag comes from. `delta 0.00 deg` was guaranteed
  by construction. It proves the locate-to-tag plumbing is intact and says nothing about whether
  the tag matches the pose the frame was RENDERED from. Recorded here so the next reader does not
  re-derive it: **that audit cannot eliminate the pose hypothesis, and the session-27 write-up
  over-claimed when it said pose latching was ruled out.**

### 3. Two suspects killed by measurement along the way

- **Head roll is NOT erased between tick and render.** BioVRDev record that this engine erases
  camera roll and ship a render-thread roll re-write; BS1R does not need one. `simhead 0 0 40`
  then `reentry dump`: the engine's own render submit receives
  `rot=(0,28303,7281)=(0.0,155.5,40.0)deg` - roll intact - and the screenshot shows the world
  rolled 40 deg. So the layer pose (which carries roll) matches the render, and roll is not a
  claim/render mismatch on this game.
- **Per-eye render orientation is provably identical.** The same dump shows both SR passes
  submitting `rot=(0,28303,0)` bit-identical, with locations 6.36 UU apart laterally
  (`ipd 63.4 mm` at worldScale 100 = 6.34 UU) and `dz = 0` at roll 0, becoming
  `dz = 4.1 UU` at roll 40 - the session-22 full-rotation right axis working as designed.

### 4. What shipped

- **`hud_capture.cpp` rewritten to vote, not to guess.** Up to 8 cb0 heads per interval into one
  640-byte staging buffer, sampled at a **stride** derived from the previous interval's distinct
  cb0 count so the samples span the whole pass (a first-8 sample is dominated by the foreground:
  measured 5/8 votes for the viewmodel at 2048x2048 before the stride went in). Clusters are
  voted; the winner is published as the world lens and the runner-up as the fg lens.
  `decode_ray_block` now enforces the offline decoder's structural zero slots, absolute
  0.001 pair agreement, and bounds on both axes. Two guards refuse a round rather than publish a
  marginal one: **majority** (a winner must exceed half the decoded samples) and **coverage** (a
  round whose stride was stale, so it only spanned the head of the pass, is discarded - this is
  the scene-change transient, and it fires exactly once entering gameplay).
- **The age gate moved into `fov_watch()`**, default 500 ms, `0` meaning "give it to me anyway
  and I will label it". Every printed line now says `FRESH` or
  `STALE - DO NOT CONCLUDE` in words. `fovaudit live` reports both lenses, the vote split, the
  stride, the sample count and the backbuffer aspect on one line, plus a `laws` line stating the
  expectation for the live aspect - no conclusion needs two log lines cross-referenced again.
- **The `fovaudit` option-derived column no longer falls back to a hardcoded 9/16** when there is
  no XR session. It uses the real backbuffer dims (`bvr::hud::backbuffer_dims`). Flat is where
  the measuring happens, and that fallback was wrong at every aspect but 16:9.
- **The claim substitution announces itself** once per session with the age and the reason, so an
  unexplained `src=live` can never hide a lens swap again.

Flat verification at 2048x2048 (the resolution the README recommends and the bug was reported
at): `WORLD tanH=1.191754 tanV=1.191754 (hfov 100.00 deg, 6/8 votes)`,
`FG tanH=0.670361 tanV=0.670361`, `lenses=2 mismatch=0 cineActive=0`, both ages 15 ms FRESH,
`ambiguous rounds 1` (the coverage guard doing its job at the menu->gameplay transition), and
**no `rendered-fov mismatch ON` line anywhere in the run** where session 27 had one within
seconds of reaching gameplay.

### 4b. The hands moving with the head was the SAME defect, seen from the other side

Reported immediately after the warp fix landed in-headset: the world stopped warping and **the
hand/gun model started moving with the headset** - the thing sessions 13-16 were spent fixing.
It is not a regression in the hands machinery. It is one claim serving two lenses.

**One projection layer carries ONE fov claim for the whole eye image, and the world and the
viewmodel were rendered through DIFFERENT frustums.** So only one of them can be geometrically
correct at a time:

| claim | world | viewmodel |
|---|---|---|
| fg lens `0.6704` (the pre-session-28 bug) | 1.78x wrong -> **warps** | correct |
| world lens `1.1918` (after the watch fix) | correct | 1.78x wrong -> **moves with the head** |
| lenses MATCHED, either claim | correct | correct |

The error is angular gain: a viewmodel feature at fg-angle `t` is displayed at
`atan(tan(t)*1.7778)`, so it swings 1.78x too far as the head turns - which reads exactly as the
gun sliding off the hand. Fixing the world did not break the hands; it moved a pre-existing 1.78x
error from the world onto the hands, and the only state where both are right is matched lenses.

**Second, coupled cause, in the bone solve.** `bones.cpp render_lock_delta` carried the comment
"with the lens match armed the rig renders through the WORLD lens ... the lens ratio k collapses
to 1". That was TRUE at 16:9 and false everywhere else: with the shipped `0.75` the real ratio at
a square backbuffer is 1.7778, so the depth constraint `wStar = k*df` and the head-split lateral
cancel were both mis-scaled - and the lateral cancel is precisely the term that stops the rig
sliding under head motion. `world_ndc` had the same hardcoded `9/16` for the WORLD lens, which is
independently wrong off 16:9. Both now read the live backbuffer aspect via
`bvr::hud::backbuffer_dims`, and with the matched fg write `k` genuinely collapses to 1 - the
assumption is earned rather than asserted.

**Flat gate, and it is the same instrument that found the original bug.** At 2048x2048,
`decode-framedump.ps1` went from two clusters to **ONE**:

```
before:  cluster tanH=1.1918 tanV=1.1918  draws=154  b0tiers[320:47 576:42 832:65]
         cluster tanH=0.6704 tanV=0.6704  draws=24   b0tiers[576:20 832:4]
after:   cluster tanH=1.1918 tanV=1.1918  draws=132  b0tiers[320:57 576:39 832:36]
```

The 576-byte foreground tier is now INSIDE the world cluster - the fg draws carry the world's
tangents. `fovaudit` agrees: `lenses=1`, `fg lens match ON (last written 115.6 deg, k=1.333333)`.
The engine accepted the wider write without clamping (115.6 deg at option 100 square; measured
`tan(57.8)*0.75 = 1.1918` == the world vertical, exact). `vrfgfov legacy on` puts the second
cluster back and `legacy off` removes it again, verified both directions - an instant in-headset
A/B.

**What flat CANNOT confirm**, stated so nobody assumes it was: the bone-solve half. With no XR
session there are no controller poses, so the hands drive never engages (`inst=0 writes=0
solves=0`) and `render_lock_delta` is never entered. The lens geometry it depends on is proven;
the solve itself needs the headset.

**IN-HEADSET: ACCEPTED, and the carry closed itself.** User verdict: "without changing anything
it's perfect, both the world and the gun/hand models". The open question was whether the
session-16 hand offsets in `vrpreset.ini` had absorbed part of the 1.78x lens error while being
tuned against it - **they had not.** No re-tune, no offset change, no need for the
`vrfgfov legacy on` comparison. The offsets were right all along and the fg lens was the only thing
wrong, which retroactively validates the sessions 13-16 calibration method: it was solving for the
rig, not papering over a projection error.

This also confirms the bone-solve half that flat could not reach. `render_lock_delta`'s head-split
lateral cancel is the term that stops the rig sliding under head motion, and it depends on
`k == 1`; the rig is now stable in-headset, so `k` really does collapse to 1 with the lenses
matched and the live-aspect model is right.

### 5. The foreground-lens aspect law, and the `0.75` it condemns

Stage 2's blocked measurement (b) is answered by the same dumps. `camera.cpp`'s foreground match
writes `fg = 2*atan(tan(worldHalf) * 0.75)`. Matching the world needs the fg VERTICAL to equal
the world vertical:

```
tan(fgHalf) * 3/4 = tan(option/2) * (h/w)
  =>  tan(fgHalf) = tan(option/2) * (4/3) * (h/w)
  =>  the constant is (4/3)*(h/w), which is 0.75 ONLY at 16:9
```

Checked against the measurement at 2750x2850 option 100: `tan(50)*1.3333*1.03636 = 1.64676`,
`fgFov = 117.4 deg`, `fg tanV = 1.64676*0.75 = 1.23507` == the world's `1.2351`, and
`fg tanH = 1.23507*0.96491 = 1.19175` == the world's `1.1918`. Exact.

So the shipped `0.75` under-lenses the viewmodel by `1.7778/aspect` - **1.78x at a square
backbuffer, which is what the README tells users to run**, and 1.84x at 2750x2850. That is the
"hands look huge" report, quantified. The fix reduces to `0.75` exactly at 16:9, so it cannot
invalidate the session-16 in-headset calibration. NOT shipped yet: it changes viewmodel scale
visibly and must not confound the warp re-test.

### Superseded: the earlier "still unmeasured" note on the world lens aspect law

At 1920x1080 the live watch reads `tanH=2.1445 tanV=1.2063`, i.e. `tanV/tanH = 0.5625 =
9/16` exactly, consistent with `tanH = tan(option/2)` and a vertical derived from the
render aspect. But 9/16 IS the render aspect here, so this run cannot distinguish
"vertical derived from aspect" from "vertical hardcoded to 9/16". Discriminating it needs a
non-16:9 backbuffer, and with `SETRES` dead that now requires an ini change plus a
relaunch. Until then the foreground-lens aspect correction is unproven and must not ship.

## Session 30 part 3: the classifier hardening's own fallout, and three wrong diagnoses

Part 1 hardened the post-FX rule; part 2 fixed the wrench and the bar colour. This is what the
hardening then broke, how it was chased, and what is still not understood. It is written at
length because the process failed repeatedly here and the failures are the useful part.

### 1. A floating screen in cutscenes, and a WORKAROUND rather than a fix

**Symptom** (user, in-headset): during the first-plasmid cinematic, once subtitles appear, a
screen floats in the middle of the view showing the same scene that is playing behind it, with
the subtitles on it. Enabling `vrcine subs frame` removed it (and made subtitles unreadable).
`vrcine postfx size` also removed it, with subtitles still fine.

**What shipped:** while `cinematic_hold()` is true, the post-FX rule falls back to SIZE-only; the
bind-flag rule returns the moment the scene releases. `vrcine postfx cine on|off`, default on.

**Why that scoping is defensible rather than arbitrary:** the bind-flag rule exists to keep
gameswf HUD art out of the eye image, which at a square render target is worth ~30 draws per
interval. A cutscene has essentially no HUD art, so the rule buys almost nothing there while
costing a visible defect. The gate is the bar draw, the most reliable edge in the mod - measured
firing at 00:06:32.211 and releasing at 00:08:22.216, with the exception logging inside that
window. Verified in-headset.

**It is still a workaround and the code says so.** We know the fallback removes the screen and we
know why the scoping is safe. We do NOT know which draw the user was seeing or why it lands on the
panel. **The missing measurement is a frame dump taken INSIDE the scene** - the one attempt landed
1.1 s early (dump at 23:59:49.704, `bar draw ON` at 23:59:50.798) and captured ordinary gameplay.

**Next instrument, and it is small:** auto-fire `frame_inspector::arm(2, 2)` on the
`bar_draw_active()` rising edge. Session 29 used exactly this and it is why that session got a
dump inside a letterbox. `arm()` has only two call sites today (the two adapters' `dumpframe`
commands), so this is additive.

### 2. NEVER take a reference to an engine D3D object from inside a detour

**This crashed a Release build on the loading screen, twice, with two DIFFERENT d3d11 faults**
(`d3d11+0x19B7EB` reading `[null+0xE5]` with `ecx=0`, then `d3d11+0x78F54` reading `[null+0x38]`
with `eax=0`), both immediately after `screen-only interval ON ... world pass absent`.

The cause was a four-line "safety" measure: the stranded-pass restore needs the game's RTV/DSV,
and the first version `AddRef`'d both on the reasoning that the game might release a view between
its `SetRT` and the draw. That reasoning was wrong twice over:

- **The game holds its own reference for its own binding**, for exactly as long as it is bound.
  There was nothing to guard against in the window the pointers are used - same thread, same
  gameswf batch, a few draw calls apart.
- **`hud_capture.cpp` already states the rule and had followed it everywhere else.** `g_curRt` is
  stored with `res->Release(); // identity only from here on`. Taking references to engine objects
  from a detour that runs ~18 million times a session, while a level load destroys and recreates
  render targets, is a far larger hazard than the one being guarded against.

Removing the refcounting entirely (raw identity pointers, nulled in `on_setrt` and
`release_resources`) fixed it. **Same shape as the session-29 `write_n` lesson: a safety measure
that creates a worse failure than the one it prevents.** Two of those in two sessions - when
adding a guard, ask what the guard itself can break.

### 3. The stranded-pass restore: shipped, measured, and NOT the cutscene fix

`PassThrough` is the absence of a routing instruction, so a pass issued after a redirect lands on
the capture RT because the redirect goes through the ORIGINAL `OMSetRenderTargets` and the game
does not rebind until the batch ends. `hud_capture.h` had stated that contract as prose since
session 19; it is now enforced. The classifier hands the game's binding back before a pass that
would otherwise be stranded, lazily (on the transition, ~28k times a session) rather than after
every redirect (~10M times).

Blend state deliberately is NOT restored: the alpha-corrected variant differs from the game's
state only in the alpha ops and the alpha write mask, so a passed-through draw renders identical
RGB. Verified by reading `fix_blend_alpha`, not assumed.

Measured working: `routes: tonemap=11010/0 post-fx=3798/0 unarmed=2340/0` - stranded zero in every
bucket with it on. It fixes a real defect. **It did not fix the cutscene screen**, which is how we
learned the cutscene draw is in the REJECTED population, not the stranded one.

### 4. Three wrong diagnoses in a row, and what actually caused each

Worth recording because the pattern is more instructive than any single error.

| # | Claim | Why it was wrong |
|---|---|---|
| 1 | The cutscene draw's source is backbuffer-sized but not a render target, so the bind test rejects it | Right in shape, never confirmed - no dump from inside the scene exists |
| 2 | It is a stranded pass; the restore will fix it | Read `post-fx=41124/28184` as covering the offending draw. That counter describes draws that PASSED the test; the offending one is in `postFxRejected`, a different population. **Two counters on one line, and the wrong one was read.** |
| 3 | The crash test isolates my change | The lever gated only the CONSUMER of the stored views. The `AddRef`/`Release` ran regardless, so the "controlled" build changed nothing relevant and cost two loads. **Before claiming one variable, check which code the variable actually reaches.** |

The one that generalises: **a counter is not evidence until you know which population it counts.**
The stranded/rejected split was designed into the instrument deliberately and then misread by its
own author within the hour.

### 5. What is verified and what is not, going into the release

VERIFIED IN-HEADSET: the wrench fix, the health/EVE bar colour, the alcohol blur unaffected by the
post-FX change, the cutscene screen gone with subtitles readable, no crash on load.

NOT VERIFIED: a full playthrough. Every fix in this session was accepted on a single check, and
two of tonight's three regressions were found by the user playing rather than by any check we ran.
The classifier changes touch every HUD frame in the game, so menus, the hack minigame, vending
machines, the Gatherer's Garden and Big Daddy FMVs are all untested against them.

## 2026-10-10 - the scene depth and the cameras, for DLSS and the alternate frame warp

Design and offline measurements: `bioshock1/TEMPORAL.md`. The engine facts it rests on,
with their status:

| Fact | Source | Status |
|---|---|---|
| Scene depth = `D24_UNORM_S8_UINT` at the backbuffer size, typeless resource (an R24X8 SRV view exists) | "D3D11 frame map" above (T1 / T34) | dump-proven, 1920x1080 |
| The world renders through `DrawIndexed` only; the scene DSV stays bound through the tonemap and the HUD | "D3D11 frame map", session 19 | dump-proven |
| Standard D3D projection: near 10 uu, far 65536 uu in gameplay (1024 in another branch), conventional depth (0 near) | the BioShock VR DLSS/DLAA community fork (MIT), `temporal_guides.cpp` comments, IDA on `BioShockHD.exe`'s finite projection builder | **measured in game 2026-10-10 09:15** (Quest 3, 2750x2850 eyes, 460 frames): the vector audit's depth-scale sweep `0.25:0.0202 0.5:0.0142 1:0.0071 2:0.0115 4:0.0127` - scale 1 lowest; vectors 0.0071 vs rotation only 0.0136 vs no motion 0.0171 |
| CalcView calls per frame | the 2026-10-10 log: `calcview in=130 out=398/s` with 130 builds/s; BRVR measured 4.2 per frame (one per call site: the render view plus movement/AI/audio consumers carrying different rotators) | measured. Exactly ONE call per frame runs inside the gameplay scene build (caller `kSceneBuildGameplayRetRva`): that one is the render view. Per-frame state must key on it, never on calls |
| The foreground pass (arms, weapon) renders through the WORLD lens | session 15/16 (`vrfgfov` match, default on) | dump-proven |
| Whether the foreground pass CLEARS depth before drawing | the 2026-10-10 19:28 run (clears logged as `\|`): `381W 8w 8w 4w 261w 10w 75w 32w 42w 3w \|` and `91W 55w 17w 11w 3w \|` - no clear until after every pass | **answered: NO.** The foreground (hands, weapon) draws into the world's own depth, first in the main pass (session 21), so there is no separate hands pass and no hands mask (`with a hands pass 0`); the later segments are more of the world after other surfaces were bound |
| The foreground draws' projection vs the world's | two frame dumps (2026-10-09 20:55, `framedump_20554*`), each draw's local-to-clip matrix in cb0 floats 40..55: the z row is A x the w row (+ B in the translation), near = -B/A | **identical**: 37 foreground draws (bake stacks 0x3DBF7C / 0x3EDCBF, the hands draw 26178 indices) and ~570 world draws all give near = 10 uu (+-1%, the local scale), the tangents match (s90). The MATRICES are consistent - but see the next row: the viewport is not |
| The viewport depth range of the foreground draws | the draw tap's census (RSGetViewports on sampled DrawIndexed calls), headset run 2026-10-10 20:48 | **measured: the viewmodel draws into viewport depth [0, 0.010]**, the world [0, 1] (and the sky [0.990, 1.000]). So the stored depth of the hands and weapon is 1% of their true device depth: decoded plainly it reads at the near plane (~4x too near for a hand at 45 uu). Any pixel with raw depth below 0.010 is viewmodel - world geometry only lands there within near / 0.99 = 10.1 uu of the eye. `temporal.cpp` re-expands that range automatically (`dlss squeeze off` to compare) |
| The frame-delta function (BRVR's DeltaClamp target): `__thiscall`, `ret 8` = (stack arg1, stack float deltaSeconds), virtual (zero static E8/E9 callers), called on two objects per frame before the scene build | lead: BRVR module+0x53D850 and its 47-byte signature (bytes 6..9 an SEH scope-table address, wildcarded). Re-derived 2026-10-10 on this exe with `disasm-rva.py`: `search` finds the signature tail (bytes 10..46) exactly once, at 0x53D85A; `dis 0x53D850` shows the prologue `55 8B EC 6A FF` and `ret 8` at 0x53E844 | static-proven; patterns `kFrameDeltaRva` + prologue + tail, byte-checked at install. Live behaviour (holding it freezes the world for one frame and the bank pays out) is BRVR's measurement, not yet this mod's |
| CalcView's final `loc`/`rot` is the camera the frame renders with | the stereo work (SR/AER eye offsets are applied there and render as expected) | assumed exact; any later camera shake or bob would show as a vector-audit residual while still |

## Session 90 (2026-10-09) - every draw's cb0 carries its eye; the fg pull is zero on the palette route

- **cb0 floats 56..58 = the eye the draw is rendered from, in that draw's LOCAL space** (float 59
  is 0). Derivation: for every draw in two sim dumps, the null point of the clip rows x, y, w
  (floats 40..43, 44..47, 52..55, `M = diag(1/tanH, 1/tanV, 1, 1) * s[R | -R*E]`) equals floats
  56..58 to within 0.05 local units - world draws and foreground draws alike. Dynamic draws that
  bake their own transform into the vertices carry zeros there (s in the hundreds; skip them).
  The row-w norm `s` is the draw's local-to-world scale (0.80 for the hands = their DrawScale).
- **The hands draw on the palette route**: 26178 indices, the 832-byte tier, a CPU-skinned
  56-byte VB, stacks `0x3EDCBF` (main) and `0x3EDC1B` (a second pass); its local space is the
  hands actor's component space. Its eye read (-1.38, +-4.00, 11.16) component units with the
  camera at (-1.374, 0, 11.166) (`PIVOTPROBE CAM`, same frame): **the fg eye is the per-eye camera
  exactly, no pull** - +-4.00 x 0.80 = +-3.2 UU, half the 64 mm IPD. Tangents 1.19174 / 1.23502 and
  rotation rows equal the world view's; the sim's submitted layer FOV (+-50 / +-51.004 deg) is the
  same frustum. Session 16's +11.5 UU was measured on the bone drive's rigid-section path and does
  not apply here.
- How to repeat: `vrhands pivotprobe on`, then `dumpframe full 2` (two present windows = both
  eyes); decode the hands draw's floats 40..59 against the CAM line.

## 2026-10-11 - the live resolution change: the engine resizes itself on WM_SIZE

`SETRES` through the viewport Exec seam faults (session 27, above), and the fault site is now
read: `+0x4C2340` is an Exec dispatcher that dereferences `this+4` first (`sub_10DC2340`: the
engine pointer of the object it was called on) - the seam handed it the wrong `this`, not a
bug in SETRES itself. It no longer matters, because the engine has a cheaper door.

Static (headless IDA, `tools\ida\vp1_viewport_resize.py`, `vp2_viewport_resize_path.py`,
`vp3_setres_device.py`, 2026-10-11, md5 `b4db411a...` == deployed):

| Fact | Where | RVA |
|---|---|---|
| `UWindowsViewport::Exec` SETRES branch parses `WxH[xBits][w\|f]` and calls the render device's **SetRes**: `device->vtable[+0xF4](device, viewport, W, H, fullscreen, colorBytes, 0, 1)`; on failure it calls the EndFullscreen helper `+0x857340`. Exec's `this` is the viewport's FExec subobject at viewport+0x44 | `vp2` lines 155-237 | Exec `+0x8525C0`, call at `+0x852B29` |
| The render device pointer | viewport **+0xA4** (`*(this+96)` from the FExec `this`) | - |
| The viewport's current size as GETCURRENTRES prints it | viewport **+0xC8 / +0xCC** | - |
| The fullscreen flag word | viewport **+0x20C**, bit 0 = fullscreen; bits 0x90 = a device is live | - |
| **The window procedure handles WM_SIZE (case 5)**: windowed (bit 0 of +0x20C clear), a device bound, `wParam != SIZE_MINIMIZED`, and `+0x857C90(viewport, w, h)` true - which is "not fullscreen AND (w, h) differs from the client's stored viewport size at client+0x88/+0x8C" - then it calls the SAME `device->SetRes(viewport, w, h, fullscreen, 0, 0, 1)` | `vp2` window procedure lines 1094-1200, `vp3` | WndProc `+0x858620`; check `+0x857C90`; SetRes call at `+0x8553FF`+ |
| TEMPSETRES, ENDFULLSCREEN, TOGGLEFULLSCREEN words exist beside SETRES | `vp2` | `+0x857340`, `+0x857470` |

So in windowed mode a change of the game window's CLIENT size is a resolution change the
engine performs itself (its SetRes, then the swapchain's `ResizeBuffers`, which core already
answers with an XR swapchain rebuild). `bioshock1r/resize.cpp` does exactly that:
`SetWindowPos` on the game thread (the window's thread; WM_SIZE is delivered synchronously
inside the call), then it waits for the HUD capture's backbuffer size to become the asked one
and reports CONFIRMED / NOT TAKEN. No engine address is called. Caveat read in the WndProc,
not yet measured: a window larger than the desktop may be clamped by Windows (the engine then
follows the clamped size; the mod logs both). The Dishonored mod reaches the same result by
calling its engine's viewport Resize directly (ABI-checked); BS1 did not need that.

**Not run in the game yet.** The proof is the log line `[resize] CONFIRMED: the backbuffer is
WxH`, followed by core's `xr: real ResizeBuffers` and the eye swapchain rebuild.

**Measured 2026-10-11 (the eighth run): the window route does NOT work on this machine.** The
client area was already 2750x1415 under a 2750x2850 render (Windows had clamped the window's
height to the desktop at creation), SetWindowPos to 3072x3072 gave a 3072x1415 client, and the
engine did nothing: no SetRes, no ResizeBuffers (the WM_SIZE branch's conditions were not met,
or the message never reached it). `resize.cpp` now calls the render device's SetRes directly
(viewport +0xA4 -> device, vtable slot 61 (+0xF4), args (viewport, w, h, fullscreen as the
viewport has it, 0, 0, 1), the viewport's +0x208 reentry counter held, SEH), logging the
device's vtable and SetRes RVAs and the function's first bytes on every call so the next run
can pin them. Unverified in the game.

### 2026-10-11 - the foreground scene node under the alternate-eye methods

The original entry inferred that this ctor consumed a one-build-stale camera and
that enabling sync would fix the arms. Run ten disproved that account. CalcView
runs first, and the ctor is the submitted player scene. Reading `current_sign()`
while it returned the already-advanced next eye introduced a whole-scene crossed-eye
regression. See the corrected call-order derivation below. A hand-disparity ratio
of 0.55-0.65 alone does not establish this camera hypothesis or a depth gain.

### 2026-10-11 - Pin the SetRes door (polish item 2)

Run 9's banner is v0.8.3-239-g720c9f7. Every confirmed call reports render-device
vtable RVA 0xE38E7C, slot 61 entry RVA 0x75F940, first bytes 55 8B EC 6A.
The slot and argument/viewport layout came from `tools/ida/vp2_viewport_resize_path.py`
and `vp3_setres_device.py`, as above. `patterns.h` now owns both RVAs, the byte signature,
and the viewport fields previously local to resize.cpp. Live requests refuse before
changing the reentry counter unless the newly resolved device matches all three.
`BioshockVR.ini` [Bioshock1R] `RenderDeviceVtableRva` and `RenderDeviceSetResRva` accept
decimal or 0x-prefixed overrides for a separately derived build; invalid values refuse,
and overrides still require the same prologue. Mismatches log both actual/expected RVAs.

SaveConfig already persists the active mode: the final ninth-run CONFIRMED at 11:34:21.973
is 1834x1900, and the post-run [WinDrv.WindowsClient] WindowedViewportX/Y are 1834/1900,
with StartupFullscreen=False. The inactive fullscreen pair remains 2750/2850. No redundant
`game_ini::write_viewport` is added; the engine's active-mode save is the persistence path.


### 2026-10-11 - Tenth-run correction: committed player-scene eye vs next eye

**Observed:** installed banner v0.8.3-248-g419b304, run 13:02:39-13:03:51. The tester
reported massive whole-scene back-and-forth flicker. During stable gameplay the log
still had continuous DLAA/AFW, no missing depth/cameras or fallbacks, and successful
sync substitutions. Those counters proved execution, not correct eye identity.

**Static derivation:** `build/fg1_camera_order.py` and `fg2_camera_calls.py`, using
`tools/ida/template.py` / `ida-run.ps1`, on staged/deployed BS1 executable MD5
`b4db411ab3e5994b6cd39f8dd91fd990`; ProcessEvent anchor verified. Xrefs and disassembly
show the only direct PlayerCalcView call in scene build at **0x4CCF5D**, before the
camera ctor call at **0x4CDC31** and frame submit at **0x4CDCD2**. RTTI identifies the
constructed node as FCameraSceneNode then FPlayerSceneNode, stored at viewport+0x1B0.
The later **0x4CDD85 -> 0x585AC0** call was wrongly treated as CalcView in old notes.
No engine RVA or byte signature changes are needed; patterns.h's derivation comments
now state the correct order and scope. Research output remains untracked.

`CalcViewDetour` stores this build's eye camera, records its temporal tag and invokes
`commit_render_view`, which advances `g_nextSign`. The subsequent ctor used that NEXT
sign to select the other eye's old camera while depth/reconstruction metadata still
named the committed eye. This alters the entire scene, explaining the world flicker.
The fix separates `g_renderSign` from `g_nextSign`: commit latches the former before
advancing the latter, and the ctor reads the latch. Root build entry clears it; a
scripted/menu build that never commits a view preserves the original ctor arguments.

**Offline reproduction:** correcting the pretend game's order BEFORE changing the
production code yielded 59 passes / 3 failures: ctor-camera error 7.89934 uu, rebuilt
world error 0.04077 vs rotation-only 0.04145, rebuilt hand error 0.1505. The fixture now
uses the ctor camera for the whole scene and maintains both per-eye stashes. This is
a regression test against the old behavior, not an assertion of the old assumed order.
The repaired run and headset outcome are recorded in TEMPORAL.md.


### 2026-10-11 - Run eleven: alternating render-eye origin moved the IK shoulders

Banner v0.8.3-251-g66a102f, 13:29:05 boot. The tester accepts the whole-scene
stability fix and reports flickering arms with stable hands, plus white pistol edges.
The two six-present captures are afw-20261011-133304 and afw-20261011-133320.
Steady log intervals have continuous DLSS/AFW and zero depth/camera/sync misses.

Code tracing finds a separate body-placement error: CalcView applies the AFW/AER
eye translation before publishing FrameContext.camXYZ. The merged arm IK uses that
field as the head/shoulder origin; the tracked wrist uses the controller mapping
based on baseXYZ and the anchor. Thus stationary wrists were attached to shoulders
that moved by one IPD on alternate frames. SequentialReentry applies its eye shift
after this publication and did not have that error. No engine field/address changes.

The camera now remembers the actual translation applied by apply_eye_offset and
subtracts only that translation from the published body origin. Render metadata and
the scene camera remain at their intended eye. Later common camera edits remain.
The production helper test covers 600 position/yaw/pitch/roll combinations, including
large world coordinates: 3600 checks, body disagreement 0.000001 uu, wrist disagreement
zero; the negative control moves the old shoulders by at least 6.397 uu.

Capture disparity fits also oppose a single foreground gain: the world and far hand
features favor unity, while nearer sleeve bands prefer different ratios (roughly
0.45 at 10-15 uu, 0.55 at 15-20 uu, unity at 45-80 uu in the first capture). These
are moving/deforming surfaces, not an independent lens/depth calibration. Diagnostic
wording now says so; unity remains the default. Headset confirmation of the arm fix
is pending. The user's new target is native stereo quality, so this is a checkpoint,
not completion of the remaining AFW work.


### 2026-10-11 - Run twelve: foreground history needs the tracking-frame transform

The 14:12:03 banner confirms v0.8.3-255-g81def2d. The tester accepts the large
arm-stability improvement and reports gaps in motion plus background-dependent
edge colour. In the nearly stationary first pair, foreground disparity is 1.000
and world 1.001, supporting the body-origin correction. The walking capture
shows broad fallback strips along the palm where the fresh eye cannot see its
far side. Old foreground had been reprojected as stationary world geometry,
although locomotion translated both the player and their tracked hands.

A capture-only translation experiment removes the broad strip; it is not a safe
general solution because render-camera motion also contains physical head motion.
The implemented solution records the existing room-to-game affine transform from
FrameContext beside each render camera in the build ring. The origin is the
existing xr_pose_to_game mapping of XR zero, the yaw is game yaw minus recenter
yaw, and the scale is the current world scale. Transporting the held camera
through old and current tracking frames carries only masked foreground through
locomotion. World samples still use the original source camera. Missing tracking
frames or a scale change refuse transport. This adds no engine memory writes or
addresses and retains no engine-object identity.

A transported foreground hint is required as well as the mesh seed: old-world
triangles can otherwise cover the moved foreground's silhouette seed during a
turn. The hint uses the transported foreground camera, then the same depth solve
and current-eye visibility validation. Current foreground keeps priority; the
old image is still rejected when the controller moves the object away. Capture
metadata now records the optional transported camera and the replay honours it.
Old captures lack the tracking transform and therefore keep their original semantics.

Host checks cover 725 transform cases, including physical head motion and invalid
frames: worst agreement with the existing controller map is 0.003974 uu at large
world coordinates, versus 17.937 uu for the world-fixed control. The curved GPU
fixture leaves 2 holes during walking/turning versus 353/360 without transport,
with zero ghosts after independent object motion and byte-identical world-only
output. These are reconstruction improvements, not a native second-eye draw.

## 2026-10-22 - The room around the flat screen

What the loading screen is, as the mod sees it: the game presents a full black 16:9 frame with the
board drawn in the middle; the mod's flat quad shows the whole frame, black included. The board's own
hint text under it is drawn dim, so a luminance key (transparent below 0.012, opaque above 0.062, the
ramp between) keeps the board and lets the room through where the frame was black, with the dim text
half-transparent over the room. Measured on the simulator with the 11:01 save: a load from the pause
menu composites `{cube, quad}` (the capture JSON's layer list), mean luma 34 against 14 for the
un-keyed board on its black.

The pause menu is not a flat-screen interval here: `[hudel] menu rides the HUD, in the world` - BS1
draws PausePC.swf as a HUD piece inside the projection layer (`screens: top = PausePC.swf -> PANEL`
while `cinematic quad off`), so the room cube never engages for it. The main menu, loading screens and
cinematics are the flat-quad intervals, and the cube is under all of them.

On the simulator the first load after the main menu already carried the cube with one splat: the
projection layer was live for a few clean frames of the intro before the cinematic quad engaged. Harmless
(the real room overwrites it), and the splat is gated on the frame's verdict so the board's own frames
never enter the cube. `vrsnap status` reports the splat and layer counts; `vrsnap reset` clears the cube.

## 2026-10-23 - The map by name, one room per level, the capture sweep

**UObject::Outer is +0x1C on this build.** Derived live, not by eye: LevelInfo+0xFC is the ULevel (the
first step of the GetFlashGUIController walk above; `object_class_name` reads 'Level'), and a ULevel's
Outer is the map package. The slots below Name (+0x28) were scanned for the one whose target is an
object of class 'Package' with a null outer of its own at the same slot - a top-level package - and
+0x1C is the only one that passes (the hash-chain and linker slots never do). The package's name is the
map: `Entry` under the main menu, then `1-Medical`, `1-Welcome`, `0-Lighthouse` as loaded. `screens::map_name()`.

**The Entry level's LevelInfo persists under every map.** The screens module latches LevelInfo from the
controller's Level pointer and re-proves it by self-reference every frame; that pointer never broke
across three loads, because the LevelInfo it found under the main menu is Entry's, the engine's
fallback level, which stays alive for the whole run. (The note under "The Flash movie stack" that a
level change frees LevelInfo is wrong for Entry's.) The map name is therefore read from the CONTROLLER's
own Level pointer on every call, never the latched one - the latched one named Entry for the whole game.

**The map name changes while the level still loads**: the controller's Level pointer moves before
gameplay resumes (`screens: map = 0-Lighthouse` 5 s into the load, `view state: GAMEPLAY` 6 s later),
so a level with a room on disk shows it around the loading board on the way in.

**The wrench is a static mesh with no actor resolved.** The palette gather's census lists every skinned
instance (splicers, doors, dead bodies, the 47-bone hands) and the wrench is not among them; it is drawn
through the static-mesh draw (RVA 0x3DBCF0) and `hands::weapon_actor()` stays null for it, so a hide by
actor never sees it. The capture sweep hides it by REACH: while the sweep runs, any static-mesh draw
record whose LocalToWorld translation is within 120 uu of the camera is the viewmodel and is drawn far
below the world. The hands go by the palette (every matrix collapsed), the legacy rig by the bone collapse.

**The sweep's timing is by the clock, not by CalcView calls**: in the simulator CalcView runs about three
times per presented frame (38 directions held 8 calls each finished in 1.1 s - too fast for the frames
to have been rendered), so a direction is held 200 ms, then splatted on request, then waited for up to
500 ms; 38 directions take 8 s. Measured on the 11:01 save: the loading screen at head yaw 0, 90, 270
and pitch -60, +60 reproduces the gameplay view at the same poses (the drain, the gurney, the lamps,
the wheel), with no hands, no wrench and no gaps in the ceiling.

## 2026-10-23 - Virtual Desktop has no cube layer: the room as a projection layer

The first headset run of the room snapshot showed black around the board. The log names it: VDXR
(the native runtime) does not offer `XR_KHR_composition_layer_cube`, so the room loaded from disk but
had no layer to go out on. The runtime now falls back to a projection layer: two 1280² swapchains, the
room drawn into each from this frame's located eye pose and fov (rotated into the cube's world-yaw
frame), submitted under the board. Views of swapchain images now use the swapchain's typed format,
since VDXR may hand out typeless textures. `vrsnap backdrop on|off` forces the fallback on a runtime
that has the cube layer. Built and installed; not yet run (the simulator test was stopped at the
tester's request).

## 2026-12-12 - The flat screen over the room: solid, rounded

- **Why menus were hard to read.** The cube-snapshot key pass (`core/gfx/cube_snapshot.cpp` `ps_key`) keyed out
  every dark pixel (luminance 0.012 to 0.062), and BioShock's menus are mostly dark, so they read see-through. It also
  cut the frame to a circle (`RoomCircle`, 0.52 on the tester's machine).
- **Two additive core options**, with defaults that keep the old look for BS2 and Infinite:
  `set_screen_key_dark` (on) and `set_screen_corner` (0).
- **BS1's settings:** no keying, no circle, corners at 0.04 of the frame's height. All three are in F10 Display.
  Accepted in the headset on 2026-12-12.
- **A captured room** ("Capture this room now") is saved per level as `%LOCALAPPDATA%\BioshockVR\rooms\<map>.cube`
  and reloads for that level every time. Delete the file to get rid of it.
- **The key pass draws straight from the backbuffer** (2026-12-27, `set_screen_one_draw`, BS1 only).
  The game leaves its own alpha in the frame: under the hack board's machinery about a fifth of it is below 1.
  The frame used to be copied into the swapchain image first and keyed over it after.
  On the Steam Frame single frames of the board showed the room through its machinery, the picture that raw alpha gives.
  The likely cause is the compositor, a separate process, reading the image between the two steps; the simulator does not reproduce the race.
  With one draw the image never holds the raw alpha, and the flicker was gone in the headset (Steam Frame, 2026-12-27).

## 2026-12-13 - The start-up windows in the headset

- **The splash** is dialog 119 in the exe's resources, sized to its bitmap (343x82). SteamVR's theater screen stretches
  it into a banner, so `startup_windows.cpp` keeps it hidden. The game creates it about 0.45 s after the mod's DLL
  starts, and each MH_EnableHook takes about 65 ms, so these hooks go first and are enabled together. When the splash
  gets through, Steam's `logs\vrclient_steam.txt` has a 344x82 shared texture at the launch.
- **The viewport window** opens about 9 s later and is white until its first frame, so it is painted black once. It
  has to be visible before the session starts: that is when Steam closes its menu in the headset. With no visible
  window the menu stays open, and the session does not get the focus until the player closes it.

## 2026-12-13 - The game window on the desktop

- **The focus.** The window procedure (RVA 0x846820) does all of the pausing in its WM_KILLFOCUS and inactive
  WM_ACTIVATE cases: it clears the viewport's focus flag (+0x268) and calls the client's MakeCurrent(NULL)
  (RVA 0x8427D0). Which of the two stops the frames was not isolated. `startup_windows.cpp` subclasses the window and
  keeps both messages from the engine. Keys need nothing: the engine's input poll releases the ones that are up.
- **The mouse.** On WM_SETFOCUS the engine calls the viewport's SetMouseCapture (vtable +0x120, RVA 0x844F60), which
  hides the cursor and clips it to the client area, so the title bar was out of reach. The mod makes that function do
  nothing, so there is no mouse look either.
- **The menu cursor.** The GUI draw (RVA 0x4473D0) puts a movie's cursor (+0xE0, flag +0xE8) on the frame while the
  keyboard and mouse are the active device: the flag at RVA 0x1686614, which starts as 1. UpdateInput (RVA 0x845380)
  clears it when it first finds a pad, but a key message sets RVA 0x1885D7C, and that brings it back until the pad is
  used. The headset then showed the cursor in the menu. The mod makes the jump over it unconditional.
- **The size.** The viewport is the eye render (2750x2850), and the engine sizes the window to match, so Windows clamps
  it to the screen. It asks in two places: CreateWindowExW, and MoveWindow at the end of every SetRes
  (RVA 0x848DE0). Both now get half the desktop's height in the same proportions. The swapchain has a size of its own
  and Present stretches it. WM_SIZE is kept from the engine too, or it could render at the window's size.
- **Resizing (2026-12-17).** The window gets a sizing border (WS_THICKFRAME at CreateWindowExW, and on every later style change through WM_STYLECHANGING).
  A drag keeps the render's proportions in WM_SIZING, since Present stretches the frame over whatever client area there is.
  Once the window has been dragged to a size, SetRes's MoveWindow keeps that size and only tells the engine the render's.
  There is no maximise button: a full-screen window would not keep the proportions.
  The engine asks for the window with its frame, so the proportions come from that size less what AdjustWindowRectEx adds for its style.
  Simulator, 2026-12-17: a corner drag to 800x700 became an 800x826 window with a 792x792 client over the 3024x3024 render, and a `vrres live` SetRes kept it.
- **The window's frame rate (2026-12-17).** The window shows the eye render itself, so there is no desktop render to make smaller without changing the headset's.
  What the window costs is the Present: the eye-sized backbuffer stretched into the window and composited by the desktop, at the headset's rate.
  While frames go to the headset, `-fpscap N` on the command line, or else `[Bioshock1R] DesktopWindowFps` (default 0 = every frame), caps how often that Present runs; a frame it skips is flushed to the GPU instead, which is all the headset needs from it.
  With no XR projection frame (no session, menus on the flat screen) the window updates every frame as before.
  `tools/xrsim-launch.ps1` passes `-fpscap 10` (its `-FpsCap`), so automated runs save the load and a normal game start keeps every frame.
  Simulator on the Mac (CrossOver with DXMT), 2026-12-17: about 160 headset frames/s either way; WindowServer took 17-25% of a core at 10 against 22-30% at every frame, inside the run-to-run spread, and game CPU and GPU did not move: the eye render is the load. A Windows desktop was not measured.
- **The start-up logos** are 16:9 and drawn in the middle of the viewport that the renderer sets at the start of a
  frame (RVA 0x752470): the window's client area, or the render target where that is smaller. Windows used to clamp
  the window to the screen, which put them at the top edge of the eye render; the small window would put them in its
  top left corner. The engine now reads the full size from GetClientRect (`startup_windows.cpp`), and they are centred.
- **Simulator, 2026-12-13:** 180 presents/s with and without the focus, the stick moves the player without it, and the
  eye swapchains stay at 2750x2850 behind a 727x737 client area.

## 2026-12-13 - The start-up logos in the headset

- **The logo movies** play before the first `PlayerCalcView`. They are 16:9 and drawn at the top edge of the frame: in
  a 2750x2850 frame their content is centred at y 778, where the frame's middle is 1425. The main menu fills the frame.
  That was Windows clamping the oversized window to the screen. The flat screen at first showed only the 16:9 band at
  the top until the first camera call. Now the engine reads the full size from GetClientRect and centres the logos
  (see "2026-12-13 - The game window on the desktop"), so the screen shows the whole frame again.

## 2026-12-13 - The effects held in front of the camera: water, injection, flashbacks

As the player surfaces after the crash, the map script plays the effect event `WaterOnCamera`. It spawns the emitter class
`FXClass.Int_SheetingWater` on the player, plus the camera shake `FXcameraClass.WaveWash`. The emitter has two sprite
emitters with `CoordinateSystem` 3, the camera's own space: one 150x300 sprite 50 units ahead with the distortion shader
`WaterOnCamera_Shader`, alive for 5 s and fading from 2 s, and a 1 s burst of splash sprites. It covers a monitor; in the
headset's field of view its edges show. `FXClass.sheetingwater` is the same sheet, present in all 20 story maps.

Thirty classes of `FXClass` work this way (2026-12-27, found by reading `CoordinateSystem` from the emitter exports), all
50 units ahead: `Rec_EyeVeins` (the first plasmid: a red flash of 300x250 with two layers of lightning),
`GathererSaveWhiteOut`, `GathererHarvestBlood`, `GathererSlugSpray`, `ScreenDrips`, `Int_Drips`, `Med_HeadSteam`,
`Rec_FrostOver`, `Damage_Left`/`Damage_Right` (where a hit came from), `PlayerDeathOverlay`, `GhostStatic`, `Int_blackout`,
`Int_TitleCard` and the fourteen flashbacks `FB_*` and `RYFB_*`. Post effects (double vision, blur, glow, desaturation and
so on) work on the whole frame and need nothing.

`lens_effects.cpp` lays every one out over the headset's view by one rule. Measured in the simulator at 50 units: a sprite
of 300x250 covers a monitor and one of 850x850 the view of a Quest 3 eye; places are in other units, the monitor's edge at
38x29 and the view's at 59x51. So sizes grow 3.7 times, places 1.6 times across and 1.75 times down. The "1960" card is a
picture, not a cover, and keeps its size. The flashbacks' photos have a factor of their own (2026-12-28, below). While a scene is on the flat screen the effects have the game's own layout. The
size is the sprite emitter's `StartSizeRange` (X min, max, Y min, max, Z min, max), the place its `StartLocationRange` and
`StartLocationOffset`. A sprite does not use the size's Z, which marks one already laid out. It has to be written in two
places:

- The template inside the class, reached through the `Emitters` of the class's default values.
  An emitter spawned later copies it. A load brings the template back as it was.
- The emitter already in the level. A saved game brings back its own copy, so the template does nothing for it. Found by
  class in the level's actor list, then through `AEmitter::Emitters`.

A flashback is one to three photos, each up for 0.5 to 0.9 s, with a white flash (`Ghost_Emissive`) at the start, between them
and at the end. The photo has a soft light border around it. The game zooms in and pans: a photo is drawn (`StartSizeRange` times
`SizeScale`) from 325x250 up to 1050x900, and all but the smallest have a `StartLocationOffset` of up to 33 to a side, so only the
last one is whole on a monitor. Laid out as a cover it reached past what the eye can see in a headset. Now every photo grows at
most 1.5 times and no larger than 525x450, and its `StartLocationRange`, which the game leaves at 0, takes the offset back: the
whole of it is in the middle, within about 33 degrees. A flash is told from a photo by its three `ColorScale` keys; a photo has two.

A photo's material is a shader with a `TextureScalar` (`DiffuseTextureAnimator`): the photo fills 0.55 to 0.7 of its sprite, and
the rest repeats its last row and column, which shows as streaks. In the view the scale is 1 and the sprite is smaller by as much.
The scalar's `CenterU`, without effect at that scale, keeps the game's value. `FB_Family`, `FB_HighJack`, `FB_Lab` and
`FB_PlaneBoard` have a plain texture instead, and it fills the sprite.

The world must not show around the photo, and nothing should frame it. The first flash of the template becomes its paper: a
copy of the photo 20000 wide, placed so that the view sees only its top left corner, inside the light border. It is drawn first,
darkens as the photos do (its `ColorScale` repeats for each) and goes with the last one, under the last flash. An emitter that a
save brings back mid-flashback has no such paper. `Blending` is an `EFrameBufferBlending`, 2 (translucent) by default. A shader
does not mind it, a plain texture lets the world through. With 1 (alpha blend) and a full alpha it is solid. With 0 (overwrite)
it is drawn after the flashes and hides them.

2026-12-30 (#67), checked on VRTest in the simulator: `Rec_EyeVeins`, `Damage_Left`, `Damage_Right`, `Int_SheetingWater`, `ScreenDrips`, `Med_HeadSteam`, `Rec_FrostOver`, `GathererSaveWhiteOut` and `PlayerDeathOverlay` each reach every edge of both eyes.
So does the flash and blood of real self-damage (the VRTest kit with `vrtest god off`, a grenade fired at the floor).
No effect showed as a rectangle.
With the per-eye camera turn on (both eyes every frame, 2026-12-31), `Rec_EyeVeins` and `ScreenDrips` also cover both eyes to every edge.
The two textureless 5-vertex gameswf fills that stay on the HUD panel are the health and EVE bar colours, not damage or water tints (`aim-and-fire.md`).

The classes are found with `StaticFindObject(UClass*, UObject* Outer, const TCHAR* name, BOOL exactClass)`, cdecl, RVA
0x6E7520. Derivation: the console's SET handler reports `Unrecognized class %s`; the call that decides it, at RVA 0x6EA910,
goes there with `UClass::StaticClass` (0x1B5CF0) as the first argument. A null outer takes a dotted path, a null class any
class.

To play one: `exec summon FXClass.Rec_EyeVeins` in the command file, in a map that holds the class (`exece` does not reach
the summon handler). The short ones need `exec slomo 0.1` first.

## 2026-12-27 - Telekinesis' whirlpool

A pull fires the effect event `TelekinesisActive` on the hands actor, which spawns `FXClass.TK_Vortex` (1.25 s, a static mesh
with the distortion material `TelekinVortex_Shader`) and the emitter `FXClass.TK_VortexEm` (streaks 200 units ahead, in its
own space). A throw spawns `FXClass.TK_Burst`. All three have the hands actor as `Base` and no bone. The mesh, read from its
vertices, is a straight cone: its mouth is 28 wide with the middle at Y -17.4, its end 5 wide at X 108, Y 1.

On a monitor the hands actor is at the eye with the view's rotation, so the cone is seen from inside. In the headset the actor
stays at the game's eye, and with a height of 28 the headset is at the cone's wall: only the lower half of the view was
distorted, with a hard edge at the horizon. `lens_effects.cpp` now puts the cone around the headset's eye every frame, with
its end on the casting hand's aim ray. Two more things were needed, both seen in the simulator: with the eye in the plane of
the mouth, the rim crossed the view of one eye, so the eye is 20 units inside; and at its own size the cone's wall was
nearer than the hands and distorted them, so it is 2.5 times larger. Seen from the eye that changes nothing else.

`Location`, `Rotation` and `DrawScale` written in place are drawn on the same frame. To see it, `exec slomo 0.12` before the
trigger; `vrhands attach find TK_` lists the actors and where they are.

## 2026-12-13 - Streaming 4096 textures

**Only textures embedded in the map file count** toward the 4095 MB of address space. The HD `1-Welcome` embeds 43
textures at 4096 with no mips stripped for streaming (the original: 2048, top five stripped). In a local experiment on
a private copy of that map, with its top mip cut, the peak was about 380 MB lower. Streamed textures cost next to no address space: with the limit lowered from 1500 to 400 MB the live ones fell from 1204 to
396 MB and the peak stayed at 3503 MB. Where those numbers live: streamed bytes at RVA `0x1867104`; the limits manager
pointer at `0x1888EF0` (constructor `0x4B69A0`, reader `0x4B6B90`, section `DefaultLimits` of the engine's
`ResourceLimits.ini`), total memory 3000 MB; the texture limit is read by `0x596A00`. `TextureStreamingMemoryLimit` and
`TextureStreamingDistanceLimit`, often suggested for `Bioshock.ini`, are not names this exe contains.

**A streamed texture cannot exceed 5,882,264 bytes (`0x59C198`) with its mips**: the size of the one read buffer
(pointer at `0x1888F0C`, allocated once, when null, by the operands at `0x4E0085` or `0x7132C9`). The streaming thread
(`0x597410`) checks it at `0x597503`, the reader at `0x73BC84`, and the merging of neighbouring reads at `0x73BED4`.
The [BioshockStreamLimit](https://www.nexusmods.com/bioshock/mods/228) ASI plugin raises all five to 22 MB at start-up, before the buffer exists; the VR mod no longer carries that patch. It was tested on a private local
copy of the HD `1-Welcome` whose 4096 textures were marked as streamed, made only for this measurement: the HD pack
itself was not changed, and nothing of it is redistributed. With the raised limit that copy is sharp, streams 1488 MB
and peaks at 3475 MB, the same after four minutes of walking.

Without it, a 2048 DXT5 texture fits (5,592,405), a 4096 one does not (11.2 MB as DXT1). The same test copy then
loads at a 3399-3411 MB peak, but streaming stops at 144 MB, against about 1200 MB, and the level stays blurry. Probably
because a pass takes only the five most wanted textures (`0x5C7760`) and the refused ones keep those places.

## 2026-12-13 - The main menu over the live lighthouse

`menu_scene.cpp`. The stock menu is `PausePC.swf` on the map `Entry`, put up by the GUI controller's
`ShowSplashScreen`, which also starts the movie named by its `SplashScreenBackgroundBinkMovie` property. The BIOSHOCK
plate is part of that movie and in no other file. The scene is a player setting, off by default (F10 Display > Main
menu, `vrmenuscene on|off`, `MenuScene` in `menu-settings.ini`), because of its memory cost (below). While it is off,
none of the steps below runs: the pause hook passes every call through, and the menu keeps its movie. When it is on
and that menu is up, the mod:

1. sets the class default `Script.enabled` off (console `set`), then `open 0-lighthouse` (11-14 s);
2. waits for `LevelInfo.bGameStarted` and for the HUD to be the top movie (15 s at most): the level's start puts the HUD
   over anything shown, and in some SteamVR sessions only 10 s after the flag;
3. restores the default and switches off this level's own 57 `Script`/`TrainingScript` actors, so the plane-crash intro
   never starts (New Game loads the map again with its scripts on, and the intro plays). The plane's luggage
   (`dyn_debris_luggage*`) is hidden: `luggageB` floats at the waterline 240 units from the camera, and the waves keep
   covering it;
4. moves the player to the camera, flying and without world collision. The player starts under water, and the water's
   fog, and the mod's camera limits, follow the player and not the camera;
5. calls `StopMovie` on the HUD, waits until the view has left the loading board's flat screen (0.2-0.5 s), then calls
   `ShowSplashScreen` with the movie's name emptied. Shown at once, the menu was seen on the flat screen, went, and came
   back in the world. The flat screen itself is hidden from the HUD's arrival on (`hide_screen`): the level's first 0.3-0.5 s
   were on it, larger than the loading board, and then gone. If the HUD is the top movie later, while the scene is up, this
   step is repeated;
6. cuts the plate out of the movie's first frame (`menu_logo.cpp`): the player's own file, decoded by the game's
   `bink2w32.dll`. The plate does not move in the movie; its outline, in the 1920x1080 picture, runs from (464, 191) to
   (1459, 535). It is a quad of its own behind the menu's. The plate and the menu's 1.8x size are for the main list only:
   the other pages fill the picture. The menu's first three frames (empty, then without CONTINUE) are drawn but not shown.

**Which page the menu shows.** Each page is a frame of the movie's main timeline. The movie interface (`movie+0x114`) has
`get_current_frame` in vtable slot 1 (RVA `0x7D7A00`, `mov ecx,[ecx+0Ch] / mov eax,[ecx] / jmp [eax+4]`). It was found from
slot 4, the advance that `0x432230` calls, and confirmed live: counted from 0, the main list is 28, Load Game 18, Options 5,
and 21 for one frame at the start. The pause menu's own list is 1 (frame label "Pause"; 47 is "Pause No DLC").
It is read after each advance, so it changes with the picture. The GUI controller's
`bIsInMainMenu` does not: the movie turns it off when any entry is pressed, also Exit, whose question stands over the list
and whose refusal sends nothing, and turns it on up to two frames away from the list's return. It is used once, to learn
which frame is the list, from a page drawn twice in a row: switched on at a stock menu that was already up, the flag is
still on when the movie's first frame, 21, is drawn.

On SteamVR the list still flashed at a wrong size as Load Game closed, although each submitted frame had the picture and the
size that belong together. The likely cause is that SteamVR can apply a quad's new picture and new size on different frames;
this was not measured. A change of size goes through three empty frames at the old size and three at the new one, and the
plate's quad stays, empty, on the pages, so that the quads after it keep their places. That ended the flash on closing.

The first opening of Load Game still blinked. The movie draws that page without its list first, and its next step (24 a
second) takes 80-110 ms in the simulator with 60 saves. The empty frames fell into it and the menu was gone for 180 ms. The
old picture is now held for 70 ms, past that step, before the empty frames.

**Looking down at this water.** The HUD is found through the target the scene is drawn into, the one with the most draws.
The sea's reflection is drawn first into a half-size target with 313-315 draws; the view itself takes 398 looking ahead
but 232 looking down. The reflection then won, the HUD was not found, and the menu was drawn into the eye image. A target
of half the frame's width or less no longer counts (`bvr::hud::set_half_size_not_world`).
The rule was on only under this menu until 2026-12-27. The flooded hall in Welcome does the same in play: at the start of
the level, looking about 40 degrees down, the reflection took 434 draws and the view 406, and the whole HUD went into
the eye image. Looking around from where a level starts, the reflection also wins in Fisheries (671 draws against 127),
SubBay, Arcadia, Recreation and Hephaestus. BS1 now keeps the rule on (the choice: `core/gfx/scene_vote.h`). DLSS SR does
not trip it, because it makes the game's own back buffer smaller.

**Many lights.** The light mask can win too (2026-12-28).
It is an RGBA8 target of the view's own size in which the lights' shadows are gathered between the view's two passes, so the size rule does not see it.
In the glass tunnel of Fisheries, at (-764, 4823) facing the round door, the mask took 286 draws and the view 252.
The HUD, the wheel and the pause menu then went into the eye image, too large and cut off.
The view is drawn in R11G11B10_FLOAT, so BS1 now lets an RGBA8 target count only when nothing else is drawn (`bvr::hud::set_light_mask_not_world`).

The scene ends when the player controller or the `LevelInfo` is another object, or the level's clock goes back. The clock
alone is not enough: a save made in `0-Lighthouse` loads the same map with a clock that can be ahead of the menu's.

**Leaving the scene for a level** (2026-12-18, #71). Continue, Load Game and New Game put `Fadeout.swf` on top, with no
panel up. The rule that puts the credits on the flat screen (the scene's menu up, no panel) took the fade too, so the view
went flat on the frame the entry was chosen. The fade now keeps the projection. The load then stops CalcView and the world:
in the simulator 1.4-8 s after the fade came up, and in one New Game run no stereo eye image was captured after it at all.
The flat screen comes up for the loading board, as on any load. Under it the scene's last stereo pair stays in place of the
room snapshot (`bvr::vr::hold_stereo`, on while the scene's menu is up): a pair is kept every 0.2 s while the menu stands,
since the last frame before the stop cannot be known in advance. The credits' flat screen stands on the same pair.

**The hack board over the machine** (2026-12-27).
The hack board stops the world as a load does, and only the room snapshot stood behind it.
The snapshot is a picture at infinity put together from every spot the player walked, so the machine and the walls near it showed doubled and moved against the board.
The last stereo pair now stands behind the board, each eye at its own pose.
The hold is on while the controller's `CurrentHackFocus` is set: the game sets it from the look alone, before the hack button works, and in the logs it stays set until the board closes.
It is read from the controller in `camera.cpp`, because the copy in `manual_reload.cpp` stops updating with no gun in hand.
The pair is drawn into the room's own projection layer, over the room and fading into it in its outer tenth (`draw_backdrop`, `hold_stereo(on, roomAround)`).
It was a second, blended projection layer first.
SteamVR and the simulator show the room past the edges of such a layer, but on a Quest 3 through Virtual Desktop the world ended at its rectangle, which causes strong motion sickness.
VDXR passes the layer's alpha on, so the cut is most likely made by Virtual Desktop's compositor; the simulator does not reproduce it.
With one layer there is nothing left for a runtime to blend.
The two-layer version was accepted on the Steam Frame through SteamVR (2026-12-27), with the head turned past the edges too.
The room snapshot used to copy the whole eye image, so each turn of the head left another gun, hand and laser in it, and they stood beside the board (headset, 2026-12-27).
Now `temporal.cpp` hands it the hands mask of the guides and the eye image as it was before the laser and the reticle.
Where the room was never seen without the hands, the picture around them fills their shape.
The mask comes from the temporal pass, which in Stereo with DLSS and TAA off runs only for the images the room is about to take, and writes nothing there (`room_wants_depth`).
An image that came without depth is passed over for up to a second (`core/vr/room_due.h`).
The fade itself is a full-frame movie drawn into the HUD capture.
Cut into the HUD's pieces, or on the menu's small screen, it showed as a framed square with holes where the pieces were carved.
While it is up the capture goes whole onto one head-locked quad 1 m ahead and 3.2 m square, past the field of view in every direction, so the fade covers the view in both eyes over the live stereo scene (`hud_elements::set_full_view`).
The capture holds the menu under the fade, so put whole over the view it showed the menu full view until the fade grew dark (#204).
Now the menu stays on its world screen, drawn from a copy of the capture core keeps on each menu frame before the fade (`HudElementPlan::keepCapture` / `useKept`).
Over it and the plate, the head-locked quad shows only a 4-texel square from the live capture's top-left corner, where nothing but the full-frame fade draws, so the world and the menu darken alike.
The menu holds still on its screen while the fade runs.
Without a parked screen, a kept capture or room for three quads, the whole capture goes over the view as before.
Checked in the headset by the tester, 2026-12-21.

**The main menu's sign** (2026-12-26, #78, `controller_models::stand`).
The game has no mesh of the plate, so the sign is a model of ours, `menu_sign.glb` beside the DLL, made by `tools/menu-sign/sign-from-stl.py`.
It is drawn by the mod as a quad per eye in the menu's layer, on its own plane, from the eyes of the frame being submitted. Without the file the flat plate stays.

- **Why it is not in the level.** An actor there is part of the eye images, which the compositor turns with the head but does not move.
  A menu's quad it places exactly. In the simulator the actor slid 12 mm against the menu at 1.2 m/s of head movement, about 10 ms of it.
- **Light.** Its own, so it does not follow the scene's: a warm lamp in front, up and to the left, and a cold fill for the night.
- **Its place in the layer list.** It stands behind the menu's quad and is listed before it. Listed after it, SteamVR did not show it until
  the menu went away. The simulator has no depth test and showed it either way.

**What pauses the world under a menu.** `LevelInfo.Pauser` is null under this menu. `ULevel::IsPaused` (RVA `0x54FF40`,
reached from the level's vtable) has a second test: the GUI controller has any active movie other than the HUD and the
harvest one (RVA `0x446620`, the native `IsPausedInterfaceActive`). The hook returns 0 while the scene is up. The script
natives `PauseGame`/`UnPauseGame` (RVAs `0x455820`/`0x4558C0`) only toggle `Pauser`, so they cannot resume this.
Natives are found through the UTF-16 `int<Class>exec<Name>` strings: their table holds no pointers in the file, the
static initialiser at RVA `0x3CE00..0x3D300` writes them.

**Two limits on calling script functions by name** (`script_call.cpp`):

- `0x380350` is the *Actor* `ProcessEvent`: it reads a level at `+0xF8` and returns without calling when that has not
  begun play. On an object that is not an actor (the GUI controller) that field is something else, so a call could be
  dropped without a fault. Calls now go through the object's own vtable slot 3.
- The base `ProcessEvent` (`0x725EF0`) returns without calling when `UFunction::iNative` is set. Numbered natives
  (`GotoState` 113, `SetCollision` 262, `SetLocation` 267, `Spawn` 278, `SetPhysics` 3970) therefore do nothing when
  called by name, and `script::call` still returns true. Call a script function that calls them: `ClientGotoState`,
  `ClientSetLocation`. This is why `Spawn` in `dropped_part.cpp` always came back empty.

**Map geography** (UE units): lighthouse about (-2050, -4620), plane tail (-2995, -896), sea level about 0-124, the moon
at yaw about -103 degrees. Burning wreckage around (-700..-300, 600..900) sets a player standing there on fire.
`vrmenuscene cam <x> <y> <z> <pitch> <yaw>` moves the camera live.

**Only the frame is drawn** (2026-12-17).
The camera is fixed, so the rest of the level is never needed under the menu.
1.5 s after the menu is shown, every shown actor that draws something (sprite, mesh, static mesh, particle draw types) and whose `LastRenderTime` is older than the level's clock at the menu's arrival is hidden with `SetHidden`.
The engine stamps `LastRenderTime` whenever it draws an actor, also into the sea's reflection, so the test uses the engine's own culling and needs no actor bounds.
The player, the controller and what they own are skipped; brushes and anti-portals are not touched.
In the simulator (Mac, CrossOver, head forward) 131 actors were kept and 1072 hidden: 795 `StaticMeshActor`, 26 `Marker`, 24 `Emitter`, fish schools, bubbles, foam, cubemap probes, the plane's tail.
The forward view did not change; facing back, the burning plane, its tail and the fire on the water were gone, only the smoke (drawn in the sea's reflection) stayed, and the frame rate rose from about 12 to about 30.
The hidden actors are saved by name and instance number (`menu-scene-hidden.txt` in the data dir, first line the camera) and hidden at the scene's start from the next load on, before its first frame.
On the second load 1062 of 1065 saved names were found; the timed pass then hid 11 more, actors the level spawns after its start, whose names differ per load.
The timed pass counts as in the frame whatever was drawn in those 1.5 s, wherever the head looked.
`vrmenuscene cull off|on|reset` shows the hidden actors again, looks again, or also deletes the file.
2026-12-29 (#350): the pass runs only after 1.5 s with the view within 20 degrees of the scene's camera.
A pass run while the head looked away (a headset not yet worn) hid the lighthouse's base and stairs, and the saved list only grows, so they stayed hidden.
The file's first line carries `v2`, so a list saved before this is looked for again.
2026-12-30: only actors behind the camera (more than 100 degrees from its heading) are hidden.
With the view level, the statue and light on top of the lighthouse are above the frame, so the pass hid them and saved them, and they were missing when the player looked up.
The filter applies to the saved list too, so an old file needs no reset.
The body transfer stands down behind the menu: its yaw write does not stick on the pinned player, and each 2 s retry moved the view 1.1 degrees for a frame.

**Memory: a level change holds two maps.** `UGameEngine::LoadMap` is RVA `0x4D7FB0` (engine vtable slot `+0x174`; the
wrapper `Browse` calls is `0x4DA970`, slot `+0x178`). It drops the old level and collects garbage (`0x6F0D30`) before it
loads the new one, but almost none of the old map's address space comes back by then. With the HD texture pack (`0-Lighthouse` 681 MB,
`1-Welcome` 769 MB on disk) the peaks, out of 4095 MB of address space, were:

| Load | Peak |
|---|---|
| Stock menu, Continue into `1-Welcome` | 3496-3530 MB |
| `0-Lighthouse` to `1-Welcome`, no menu scene | 3742 MB |
| The same with the original 196 MB `0-Lighthouse` | 3772 MB |
| Menu scene, Continue into `1-Welcome` | 3859-3892 MB, and one crash in eleven loads |
| The same with the original 196 MB `0-Lighthouse` | 3864-3892 MB (four of those) |
| Menu scene, Continue into a private test copy of the HD `1-Welcome`, its 43 embedded 4096 textures cut to 2048 | 3483-3506 MB, four loads |

The crash is a buffer creation returning `E_OUTOFMEMORY`; the game then maps the null buffer. The save is
sound: it loaded in the other runs. On the Steam Frame the HD map crashed in both tries (Continue from the menu, and
leaving the lighthouse after a new game).

Without any HD texture pack (the game's own maps: `0-Lighthouse` 196 MB, `1-Welcome` 227 MB on disk), loading the same
`1-Welcome` save from the menu's Load Game page, four loads each, the peak read 30 s after the level is up:

| Load, no HD pack | Peak |
|---|---|
| Stock menu into `1-Welcome` | 3261-3292 MB |
| Menu scene into `1-Welcome` | 3388-3410 MB, no crash |

The scene costs about 125 MB there, against about 360 MB with the HD maps, and leaves about 685 MB of the address space free.

Only embedded textures matter here: see "Streaming 4096 textures" above. In a local experiment, the main menu over a
private copy of the HD `0-Lighthouse` with its textures converted to streamed ones peaks at 3082 MB, with 846 MB
streamed. Those test copies were made on one machine to find where the address space goes; the HD pack itself was not
changed, and nothing of it is redistributed.

What did not lower the peak: the smaller `0-Lighthouse`, a D3D11 `Flush`, `IDXGIDevice3::Trim` (8 MB) or a heap
compaction after the collection, a stop on `Entry` between the maps, and loading the scene with the client's
`TextureDetail*` one step lower. The console's `flush` hangs the game in stereo.

## 2026-12-28 - Level-load peaks with and without the VR menu

The question of issue #210. Build `683fa3f` of `staging` (the F10 art still PNG), the simulator on Windows 11, one
`1-Welcome` save, Continue from the main menu, a wait until the memory stood still for 10 s, then `open 1-Medical`. On disk
`0-Lighthouse` was 248 MB, `1-Welcome` 304 MB and `1-Medical` 298 MB. The numbers are the `[memprobe]` lines, out of 4095 MB
of address space, lowest to highest:

| Main menu | Runs | In use when `1-Welcome` is entered | Peak in `1-Welcome` | Peak in `1-Medical` |
|---|---|---|---|---|
| Stock, F10 never opened | 6 (5 for the last column) | 1762-1782 MB | 2248-2316 MB | 2245-2265 MB |
| Stock, F10 opened and closed before Continue | 3 | 1764-1798 MB | 2265-2344 MB | 2265-2317 MB |
| Stock, F10 open during both loads | 4 | 1776-1788 MB | 2237-2279 MB | 2237-2279 MB |
| Live lighthouse (`MenuScene` on) | 4 | 2064-2132 MB | 2277-2316 MB | 2274-2322 MB |

- The F10 panel does not raise the peak by an amount these runs can show: equal runs differ by up to 80 MB.
- The live lighthouse holds about 300 MB more while the next map starts to load, but the peak comes later, in the level.
  On average that peak is about 30 MB higher, inside the spread.
- The peak in `1-Medical` is mostly what `1-Welcome` still held at the change.
- 1024x1024 and 3036x3148 eyes gave the same peaks. Both are in the table.
- The numbers do not carry over to a translated D3D11 (CrossOver, the Steam Frame). The 2026-12-13 runs above, on a Mac
  with other maps, peaked about 1 GB higher, and there the lighthouse cost 125 MB. The likely reason is that the
  translation layer keeps texture memory in the game's own address space. Not measured on the Frame.
- "The VR menu" here is what exists today: the F10 panel and the lighthouse. Repeat the runs when our own main, save and
  options pages replace the game's (issues #81-#83).

## 2026-12-28 - One skinning for both eyes

The game skins its skeletal meshes on the CPU.
The skin dispatch (`kSkinDispatchRva`, called from 0x5E2DB0) gets the frame's `FFinalSkinVertexStream`s, gives a dynamic vertex buffer to each stream that has none, skins into it and waits for the workers.
A stream that still has a buffer is not skinned again.

Stereo builds the scene twice a frame, and the second build skinned everything again.
The reason is the render device's Lock (0x752470, vtable slot 93), which runs once per scene build and calls the pool reset (`kDynPoolResetRva`).
The reset takes every dynamic buffer from its stream and rewinds the ring the buffers are cut from.
The skinned vertices do not depend on the camera, so the second result was the same.

`skin_share.cpp` replaces the reset in the second build only.
It takes the buffers from every stream except the skinned ones, because sprites and particles do face the camera.
It does not rewind the ring, so the second build takes new space and the kept vertices stay whole.
The reset of the next frame frees everything, as before.
A mesh can change its level of detail between the eyes; the size of its stream then differs, and the dispatch detour takes its buffer away so that it is skinned again.

Measured in the simulator, Stereo, 2736x2836 per eye, no frame limit, standing still:

| Scene | Skinned again | Shared | Second eye's dispatch |
|---|---|---|---|
| Neptune's Bounty, 9 streams | 127 fps | 141 fps | 0.62 ms, then 0.001 ms |
| Medical Pavilion, 6.6 streams | 209 fps | 227 fps | 0.38 ms, then 0.004 ms |

`skinshare status` logs the streams and the time per eye since the last status, and `skinshare off` gives the engine's own behaviour to compare with.
The addresses were found by reading the device's Lock and the dispatch in the current exe; the two vtables are named by their RTTI.

## 2026-12-28 - One texture priority pass for both eyes

The frame submit (`kFrameSubmitRva`) does not touch the picture.
It is the priority pass of the texture streamer, the owner of `Level.blk`, and it runs at the end of every scene build.
It stores the camera, clears the priority of every streamed resource and sets it again from the build's lists of visible objects and their distance (0x5C68F0, with the inlined `FVisibilityPriorityStrategy`).
Then it sets the event `ProcessView`, which wakes the streaming thread; nothing else signals or reads that event.
The visible lists are only read, so a build whose pass is skipped leaves nothing behind.

In Stereo it ran once per eye, and the second result replaced the first after a few milliseconds.
`SubmitDetour` now runs it in one of the two builds.
The eyes take turns by frame (`texture_order_turn.h`): each lens sees a band at its outer edge that the other one does not, and with a fixed eye the textures in the other band would only get the priority of hidden objects.
A frame without a second build runs it in the first.
Found by decompiling the function, its callees and the place that creates the event.

## 2026-12-29 - The skinner's inner loop

`VertexSkinTask` runs one loop over the rigid vertices and one over the skinned ones (`kSkinVerticesRva`).
Both are written with SSE, but each vector is first stored to the stack as three floats and then read back as one.
The processor cannot forward such stores to the read, so it waits for them, several times per vertex.
The skinned loop also puts the position and the three basis vectors through all four bones and adds the results.

`skin_kernel.h` replaces the function: it reads the vectors directly, blends the four bone matrices first and transforms once.
The algebra is the same, so the result differs only by float rounding.
The engine also sets the rounding to truncation for the loop; ours leaves it alone.

The main thread waits for the workers in the dispatch, so the gain is its own.
In Neptune's Bounty with 9 streams, the first eye's dispatch went from 0.58 ms to 0.20 ms (simulator, `skinshare status`).
The function has two more callers (0x5962FD, 0x6768E2), which get the same replacement.

## 2026-12-29 - Constants that did not change

The draw preparation (0x7763C0) uploads the shader constants of every draw, once for the vertex stage and once for the pixel stage.
Both go through `kConstantUploadRva`: it takes the next of 512 buffers of a size class, maps it with DISCARD, copies the constants and unmaps it.
The caller then binds the buffer if it is not the one it bound last.

The pool starts with a pointer to its size classes (`constant_reuse.h`, `Ring`): the next index at +4, the 512 buffers at +8, 20 bytes per class.
Up to 16 floats go into class 0, and every further 64 floats take the next class.

In Neptune's Bounty a stereo frame has about 1200 draws, so 2400 uploads of about 500 bytes.
39 % of them repeat the upload before them in the same stage, or its beginning.
`constant_reuse.cpp` returns the last buffer for those, so the draw skips the map and the bind.
The buffer must still be the newest one of its class, which proves that nothing has overwritten it.

## 2026-12-29 - Shadow maps once for both eyes

The lamps' shadows are what makes the glass tunnels of Neptune's Bounty slow: about 3.4 of 10 ms of the main thread for both eyes.
0x692AB0 collects them for a view: for every lamp and every caster it chooses a map size from the size on the screen, rounded up to 16, and packs the maps into one 1024x1024 atlas.
When the atlas is full it draws what it has (`kShadowBatchRva`) and starts again, which gives up to 37 batches a view there.

A batch has four steps: clear the atlas, draw the depth of every caster as the lamp sees it, make a 256x256 copy of the atlas, and project every shadow onto the picture.
Only the last step depends on the eye.
Its record of a shadow (0xD0 bytes, built by 0x690FE0) holds the lamp, the casters, the lamp's matrices, the rectangle in the atlas and the fade.
The words at 0x18, 0x1C and from 0xC4 on are never written, and a lamp's shadow leaves 0xBC and 0xC0 out too, so they differ without a reason.

`shadow_share.cpp` gives every batch of the first eye an atlas of its own.
When a batch of the second eye has the same records, it runs with that atlas and without the first three steps.
83 to 100 % of the second eye's batches do; the others contain a map whose size differs between the eyes, and are drawn as before.
The engine finds the atlas through two texture objects (`kTargetsShadowAtlasOffset`, `kTargetsShadowSmallOffset`), so their views are exchanged for the length of the batch and put back.
An atlas with its copy takes 4.25 MB of video memory, and they are made as batches need them.

## 2026-12-29 - Room in the shadow atlas

0x692AB0 fills one atlas at a time: it walks the list of all shadows that are left and asks `kAtlasFindRva` for a place for each, first within the part of the atlas already in use, then in all of it.
The search walks a tree of rectangles and has no memory, so in a full atlas every question visits every node.
In the glass tunnels, with up to 24 atlases a view, that took 0.55 ms a frame for both eyes.

`shadow_pack.h` keeps for every node the side of the largest square that still fits below it and passes over what is too small.
It ends at the node the engine's own search would end at, and the engine splits that node as before, so the atlases come out the same.

## 2026-12-29 - How a shadow gets onto the picture

The last step of a shadow batch lays every shadow on the picture by itself (0x76E030, slot 0xE0 of the render device's vtable), up to 260 times an eye in the glass tunnels.
Each takes two draws of a box, which is the part of the lamp's light the shadow can be in.
The first marks in the stencil buffer the pixels whose surface is inside the box; the second reads the depth of a marked pixel, finds its place in the shadow map and writes how much light is taken.

There are two kinds, told apart by the word at 0xB8 of the record:

- 0: a lamp's shadow. It is added to one channel of a picture that the lighting reads later. The channel is in bits 14 and 15 at 0x90 of the lamp.
- 1: a shadow without a lamp. It multiplies the picture by the colour at 0xBC (squared, with a linear alpha), and fades out over the distance at 0xC0 behind the end of the shadow map.

A record without casters has a texture at 0xB4 instead of a map and shades a whole light.

A character can have both kinds at once, and the engine takes the second away as the character walks out of the place that gives it.
Its colour starts near white and darkens over about ten frames, so the shadow fades in; at the end it leaves the list at full strength, so it vanishes in one frame.
In Neptune's Bounty this happens to splicers about a step from the door at the end of the glass corridor, with and without the mod's own handling of the shadow maps.

The record has two matrices from the world to the lamp, at 0x20 and 0x60.
They differ in the depth: the first reaches 1 where the shadow map ends, the second where the box ends.
The rectangle at 0xA0 is the map in the atlas, and its centre is half a texel off the middle.
Around an edge, where the small copy of the atlas is above 0, the shader takes a 3x3 tent of comparisons, elsewhere a single one at (-1, -1).

Laying all shadows of a view in one pass of our own gave the same picture and saved 0.3 to 0.5 ms of the main thread a frame.
It cost the graphics card 0.1 to 0.7 ms more an eye than the engine's draws, and the frame rate fell in the tunnels, so it is not in the mod.
There the card is as busy as the main thread: at 2736x2836 an eye on an RTX 5080 it needs about 8.5 ms a frame, 4 of them for the lit surfaces and 2 for these shadows.
