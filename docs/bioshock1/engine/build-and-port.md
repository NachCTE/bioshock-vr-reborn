# BS1 engine notes - Build, port and crash triage

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## Legacy Edition port (2026-12-11)

The 2026-12 update is a full relink: `.text` grew from 0xBCD8EB to 0xED053B, a new `.2k`
section appeared, `.rdata`/`.data` moved, and the window title now reads "BioShock: Legacy
Edition". Four or five promo screens sit in front of the main menu; only B closes them.
Image base is unchanged (0x10900000, still ASLR-rebased at runtime).

**Method:** `tools/rva-port.ps1 -Old <2022 exe> -New <2026 exe> -Rva ...`. Get the 2022 exe with
DepotDownloader (`-app 409710 -depot 409711 -manifest 2054297745673814910 -filelist` with a
`regex:(?i).*BioshockHD\.exe$` line; the full depot is 23 GB). Code RVAs are matched by a byte
signature with relocated dwords and in-text rel32 calls wildcarded, grown until unique. The
"same" column is how many bytes agree from there on (cap 4096). Data RVAs are matched through
every relocated text xref that points EXACTLY at them, by matching the xref's code and reading
the new operand; the result is the vote. An earlier `[rva, rva+8)` window picked up neighbouring
globals and mis-voted `kRenderMgrGlobalRva` and `kThreadDivisorRva`. Exact-only voting is
unanimous for every entry.

**Independent checks:**
- All 11 named vtables agree with an RTTI-name lookup in the new exe (TypeDescriptor, then
  COL, then vtable).
- The XInput IAT slots were read from the import table (ord 2 GetState, ord 3 SetState; their
  order swapped).
- `kRenderMgrGlobalRva` is the `A1` load at flush +4 in both builds.
- `kPadConnectedFlagRva` is compared and written (`A3`) inside the new `UpdateInput`, which is
  viewport vtable +0x118; the runner-up candidate is never referenced there.
- Vtable slots were re-read: PlayerWeapon +0x304/+0x2FC give the ported impls, and AShockPlayer
  +0x360/+0x35C are overrides in both builds with the same +0x40 spacing.

| Constant | 2022 | Legacy Edition | Evidence |
|---|---|---|---|
| kRenderFlushRva | 0x61D0F0 | 0x62F5A0 | sig 16, same 3792 |
| kDrainRva | 0x61CAE0 | 0x62EF90 | sig 32, same 208 |
| kPumpLoopRva | 0x61D1D0 | 0x62F680 | sig 16, same 3568 |
| kFrameSubmitRva | 0x585AC0 | 0x597920 | sig 24, same 887 |
| kSceneBuildRva | 0x4CCE70 | 0x4DAEE0 | sig 64, same 70 |
| kSceneBuildGameplayRetRva | 0x850EF0 | 0x842430 | sig 16, same 229 |
| kFlushPointRva | 0x61D260 | 0x62F710 | sig 16, same 3424 |
| kViewportExecRva | 0x8525C0 | 0x843AB0 | sig 32, same 277 |
| kClientExecRva | 0x850DE0 | 0x842320 | sig 32, same 168 |
| kEngineExecRva | 0x4C5970 | 0x4D3A10 | sig 24, same 127 |
| kExpectedWeaponFireStartImplRva | 0x226840 | 0x22E1A0 | sig 16, same 1129; vtable +0x304 |
| kAbilityFireStartImplRva | 0x1BC220 | 0x1C1250 | sig 16, same 4096 |
| kExpectedWeaponInitDamageRva | 0x226050 | 0x22D9B0 | sig 32, same 3161; vtable +0x2FC |
| kAbilityInitDamageRva | 0x1BBD80 | 0x1C0DB0 | sig 16, same 4096 |
| kExpectedWeaponFireStartRva | 0x225B20 | 0x22D490 | sig 16, same 976 |
| kExpectedWeaponAimErrorRva | 0x226A00 | 0x22E360 | sig 16, same 681 |
| kExpectedPawnViewPointRva | 0x3CB990 | 0x3D6BF0 | sig 24, same 4096 |
| kExpectedPawnViewDirRva | 0x3CB9D0 | 0x3D6C30 | sig 24, same 4096 |
| kExpectedActorTraceRva | 0x547BD0 | 0x55A440 | sig 16, same 4096 |
| kFgSceneNodeCtorRva | 0x56DC30 | 0x580610 | sig 32, same 186 |
| kRenderTidGlobalRva | 0x13784E4 | 0x1888E94 | 5/5 xrefs |
| kRenderMgrGlobalRva | 0x1356590 | 0x1866FE4 | 9/9 matched xrefs; flush `A1` |
| kFrameIdPairRva | 0x13AF7E8 | 0x18B7248 | 4/4 |
| kPumpKickEventPtrRva | 0x13566C4 | 0x18670F4 | 2/2 |
| kRenderThreadObjRva | 0x13566CC | 0x1867100 | 38/38 matched |
| kForceNonThreadedRenderRva | 0x1375BD4 | 0x1888610 | 32/32 matched |
| kNumHwThreadsRva | 0x11B69FC | 0x16855F0 | 10/10 |
| kThreadDivisorRva | 0x11B7A00 | 0x16855F4 | 8/8 (now adjacent to the numerator) |
| kGameEnginePtrRva | 0x1375368 | 0x1885DE4 | 27/27 matched |
| kPadConnectedFlagRva | 0x11B7A10 | 0x1888638 | 10 matched; written in UpdateInput |
| kXInputGetStateIatRva | 0xBCF8E0 | 0xED29C4 | import table, ord 2 |
| kXInputSetStateIatRva | 0xBCF8DC | 0xED29C8 | import table, ord 3 |
| kGNamesDataRva | 0x13904EC | 0x1897F14 | 38/38 matched |
| kFNameHashRva | 0x1370EC0 | 0x187D8C0 | 12/12 matched |
| kEventVtableRva | 0xE2D584 | 0x11A40C0 | 38/38 matched (no RTTI name) |
| kFgSceneNodeVtableRva | 0xE1846C | 0x119118C | 2/2 (ctor store) |
| kNearClipRva | not derived | 0x1686728 | the 10.0 the scene node's finisher (0x580770) loads beside the far distance, at 0x5815EA and 0x581640; 13 references |
| kUserSettingsVtableRva | 0xDA3878 | 0x111B284 | RTTI |
| kClientVtableRva | 0xE4DBE0 | 0x11C1978 | RTTI |
| kViewportVtableRva | 0xE4E448 | 0x11C2100 | RTTI |
| kEngineVtableRva | 0xE0DFF4 | 0x1186F18 | RTTI |
| kAttackAbilityVtableRva | 0xD7E9D4 | 0x10F588C | RTTI |
| kShockPlayerVtableRva | 0xD82BB8 | 0x10F9A80 | RTTI |
| kPlayerWeaponVtableRva | 0xD8FF58 | 0x1106F50 | RTTI |
| kHandsVtableRva | 0xD8A28C | 0x1101280 | RTTI |
| kSkeletonInstanceVtableRva | 0xE19ACC | 0x11926E0 | RTTI |
| kUClassVtableRva | 0xE2F04C | 0x11A5BB4 | RTTI |
| kNativeConstantAnchorRva / kProcessEventRva (hands.cpp) | 0x375140 | 0x380350 | sig 16, same 4096 |
| kFrameDeltaRva | 0x53D850 | 0x5500C0 | sig 32, same 4096 |
| kActorAttachToBoneRva | 0x379EF0 | 0x3850F0 | sig 16, same 2618 |
| kLevelDestroyActorRva | 0x52D350 | 0x53FBA0 | sig 48, same 2186 |
| kStaticConstructObjectRva | 0x700500 | 0x6EFDF0 | sig 16, same 4096 |
| kTkViewRayRva | 0x1C0F70 | 0x1C5F90 | sig 16, same 4096 |
| kActorGetBoneCoordsRva | 0x544FA0 | 0x557810 | sig 16, same 3958 |
| kFindFunctionRva | 0x6F5F70 | 0x6E5820 | sig 16, same 1395 |
| kFindFieldRva | 0x1AE5A0 | 0x1B35E0 | two byte-identical copies in the new exe (0x1B35E0, 0x410730). 0x1B35E0 has the same 14 E8 callers as the old one, including console GET/SET (new 0x6EA4D0) at the same +0x356/+0x474. 0x410730 has 2 callers, both in new code |
| kFlashCallMethodRva | 0x427220 | 0x432510 | sig 32, same 3968 |
| kFsCallbackTestRva | 0x804105 | 0x7F4A45 | instruction read back: `39 05` + slot |
| kFsCallbackUserRva | 0x804118 | 0x7F4A58 | instruction read back: `FF 35` + slot-4 |
| kFsCallbackCallRva | 0x80412E | 0x7F4A6E | instruction read back: `FF 15` + slot |
| kFsCallbackSlotRva | 0x1380D68 | 0x1891780 | 4/4 matched, and all three sites agree |
| kPostEffectRunRva | 0x7C9CB0 | 0x7A9EC0 | sig 48, same 1013 |
| kSkinGatherRva | 0x3ED660 | 0x3F88A0 | sig 16, same 1840 |
| kDynPoolResetRva | - | 0x7A2870 | derived on this build: called from the device's Lock (0x752470); rendering-and-lenses.md "One skinning for both eyes" |
| kSkinDispatchRva | - | 0x76F3C0 | derived on this build: called from 0x5E2DB0; same section |
| kSkinVerticesRva | 0x5EBAB0 | 0x5FDCD0 | derived on this build: called by `VertexSkinTask`, which the gather queues; [The skinner's inner loop](rendering-and-lenses.md) |
| kConstantUploadRva | - | 0x7B1020 | derived on this build: called twice by the draw preparation (0x7763C0), before `VSSetConstantBuffers` and `PSSetConstantBuffers`; [Constants that did not change](rendering-and-lenses.md) |
| kShadowBatchRva | - | 0x693520 | derived on this build: holds the string "Render Shadow Infos %i"; [Shadow maps once for both eyes](rendering-and-lenses.md) |
| kShadowDepthRva | - | 0x6BA1C0 | derived on this build: the first loop of the batch calls it for every shadow |
| kShadowBeginRva, kShadowEndRva | - | 0x76D530, 0x76D5E0 | derived on this build: slots 0x14 and 0x18 of the render device's vtable (RVA 0x11B13D8), called by the batch before and after that loop |
| kAtlasFindRva | - | 0x692830 | derived on this build: 0x692AB0, which fills the shadow atlases, calls it twice for every shadow; [Room in the shadow atlas](rendering-and-lenses.md) |
| kStaticMeshDrawRva | 0x3DBCF0 | 0x3E6F40 | sig 16, same 765 |
| kSkelInstEvaluateRva | 0x597CF0 | 0x5A9E20 | sig 48, same 4096 |
| kRenderDeviceVtableRva | 0xE38E7C | 0x11AE2C0 | 21 votes; RTTI `.?AVUD3DRenderDevice11@@` |
| kRenderDeviceSetResRva | 0x75F940 | 0x74EB50 | body changed (no signature past 24 B). Taken from slot 61 of the new render-device vtable; the old slot 61 is exactly 0x75F940. Head `55 8B EC 6A FF 68` matches kRenderDeviceSetResPrologue |

**Struct offsets.** The engine functions match byte for byte for hundreds to thousands of bytes,
so the displacements inside them are unchanged. The one layout change found is
**`UShockUserSettings::HorizontalFOV`, which moved from +0x8C to +0x9C**: the scan rejected the
object at +0x8C. A live read of the object lines up with the ini order: MouseIconScale (+0x94,
+0x98), HorizontalFOV=100 (+0x9C), the mouse bool bitfield (+0xA0), SettingVersion=2 (+0xA4).
The update also added ini keys after it (bHasSeenLegalDocument, PromoBootCount, ...). The
accepted probe reads 100, and the claimed hfov is 100.

**Sim-verified (2026-12-11, xrsim, flat) on the main-based port; the staging run is in STATUS:**
- The host build is VERIFIED.
- All four aim impls resolve.
- VRSTEREO READY: reentry doubles the frame (`nested`, `2nd=15/s`).
- The AHands scan accepts the rig.
- The UserSettings scan accepts the object, and the projection layer claims hfov 100.
- The game renders in gameplay.

**Wrench:** staging has no #96 pose pin - its palette hands and handback cover the same ground
(see STATUS). Nothing has been checked in a headset.


## Process / module layout

- 32-bit x86, PE32, sections `.text .rdata .data .rsrc .reloc`.
  **LAA flag: YES** (Characteristics 0x0122 - verified 2026-07-23 via `tools/check-laa.ps1`).
  4 GB address space available for stereo render targets.
- **D3D11 renderer confirmed live at runtime** (2026-07-23, first Present hook log):
  feature level 0xB000 (11_0), backbuffer DXGI format 28 (R8G8B8A8_UNORM), 2560Ãƒâ€”1440,
  `windowed=0` - the game defaults to **exclusive fullscreen** (relevant to DR-7: borderless
  test still pending). D3D9 fallback path exists in the binary but is not the default.
- Renderer single-threaded by default (`UseMultithreadedRendering=False` in Default.ini).
- **Boot sequence pauses while the window is unfocused** (observed 2026-07-23: launched in the
  background, the game rendered frames but never advanced past the intros - no PlayerController,
  no CalcView calls - until the window was foregrounded). Automated tests must foreground the
  window (`SetForegroundWindow`) before expecting gameplay-side hooks to fire. Since 2026-12-13 the mod keeps the
  game running without the focus (see "The game window on the desktop").
- UI = Flash .swf via embedded gameswf (source path `...\d3ddrv\src\gameswf` in exe strings).
- Havok 2012.2.0 r1 static; FMOD Ex via fmodex.dll; Bink 2 via bink2w32.dll.
- **Several copies of the game can run at once, given `-changevideo`** (Legacy build, 2026-12-18).
  Without it a second copy hands its command line to the first and quits with exit code 0 before it creates a device.
  This is the stock UE2 instance check in WinMain: `FindWindowEx` for the main window class, `GetProp(..., "IsBrowser")`, then `WM_COPYDATA` to the window it found.
  The check is skipped when the command line holds `-changevideo` (read nowhere else in the exe) or `-TestRenDev`.
  The named mutex `Global\BioshockHD_Bioshock1_IsRunning` refuses nothing: WinMain throws away the `GetLastError` result after creating it.
  Steam does not refuse a second copy either: it tracks the new process, and only the check of the running client, its app id and the subscription ends the game (with a message box and exit code 1).
  Every content, config and shader-cache path in `Startup.ini` is `..\..\`-relative, so a sibling folder of `Build\Final` with its own copy of Final's files loads the same game (`tools/instance.ps1`).
  The game writes `ShaderCache.pcs11` and the `*.cache` files in its own folder, which is why such a folder copies Final's files instead of linking them.
  The settings and saves come from `SHGetFolderPathW`, which follows the process's `USERPROFILE`, so a launch with another `USERPROFILE` gives a copy its own `Bioshock.ini`, `Running.ini` and saves (`tools/xrsim-launch.ps1 -Inst`, 2026-12-26).
  The window property `IsBrowser` is what a second start looks for: with it removed from a running copy's windows, a normal start beside that copy runs (2026-12-26).

## Signature / symbol table

| Name | Pattern / method | Module | Build | Found by | Status | Date |
|---|---|---|---|---|---|---|
| `APlayerController::eventPlayerCalcView` | FName-chain: find wide string `"PlayerCalcView"` Ã¢â€ â€™ its FName-init xref Ã¢â€ â€™ `89 0D` (`MOV [imm32], ECX`) store of the FName index Ã¢â€ â€™ walk xrefs back to MSVC prologue `CC CC CC 55 8B EC` | BioshockHD.exe | 2022-04-13 | ported from itsloopyo/bioshock-remastered-headtracking `src/memory.rs` (MIT); C++ port: `core/hooks/pattern_scan.cpp` used by `game/bioshock1r/patterns.cpp` | **RESOLVED live: RVA 0x1BE7A0** (scan: 1 wide-string match, 1 string xref, FName global +3 xrefs, exactly 1 candidate past the init-site filter). Exe loads rebased (ASLR observed, base 0x0FB20000) - RVA is the stable identifier; the live-memory scan is relocation-transparent. | 2026-07-23 |
| PlayerController FOV (live) | `PlayerController + 0xE0` (float, degrees) | BioshockHD.exe | 2022-04-13 | itsloopyo `FOV_LIVE_OFFSET`; `kFovLiveOffset` in `patterns.h` | **readable, but NOT consumed by the renderer.** Reads 100.0 by default. 2026-07-24 automated flat A/B (command-file seam + window screenshots): writes of 60/137/140 leave the rendered frame pixel-identical, in real gameplay AND the menu attract scene, under BOTH `HorizontalFOVLock` states. The earlier "override widens view" (DR-4) was observed only through the VR projection layer, where the fov CLAIM follows the written value - a claim-side artifact, retracted. The field also does not mirror the video-option FOV (option applied while field kept reading 100). In-headset swim calibration measured the true render at ~100 = the settings value. Treat this field as telemetry-only; the real control is the video option (see Config/ini facts). | 2026-07-24 |
| `UShockUserSettings*` global | static pointer at **RVA 0x136AFA0** (`.data`); the object's **`+0x8C` = HorizontalFOV (int32, degrees)** | BioshockHD.exe | 2022-04-13 | runtime value-scan narrowing via the command seam (`memscani 130` -> user changed the video option to 100 then 117 through the in-game UI -> `memrescani` collapsed 662 candidates to 4 stable copies -> per-copy poke + screenshot img-diff found the consumed one -> `memptr` found the static root -> RTTI walk `vtable -> COL -> TypeDescriptor` read `.?AVUShockUserSettings@@`) | **RESOLVED + CONSUMED PER FRAME.** The renderer reads this field live: poking it mid-game changes the render immediately, no options APPLY needed. **NO code clamp past the UI cap: 145 renders wider than 130** (monotonic img-diff 117->130->145). Integrity check for resolution: the object's vtable == exe base + **0xDA3878**. NOTE the field is an **int32** - an ini float would serialize as `130.000000`, the bare `130` gave the type away; float scans cannot see it. `UD3DRenderDevice11` (vtable RVA 0xE38E7C) keeps a passive copy at `+0x74` - poking that changes nothing; two further copies (one heap-rooted, one at `[0x136A370]+0xCC`) are also passive. | 2026-07-24 |

(Add one row per symbol as they land in `src/game/bioshock1r/patterns.cpp`.)

## Known structures & conventions

- **FRotator** = 3Ãƒâ€”i32 `{Pitch, Yaw, Roll}`, 65536 units per full turn. Roll is
  clockwise-positive. UE convention: forward = +X, right = +Y, up = +Z.
- **FVector** = 3Ãƒâ€”float, Unreal units. World scale unknown - assume ~50 UU/m until calibrated
  in M3 (config `worldScale`).
- `eventPlayerCalcView` hook signature (thiscall):
  `(APlayerController* this, AActor** view_actor, FVector* camera_location, FRotator* camera_rotation)`
  - view_actor is an out-param (pointer to actor pointer; corrected 2026-07-23 from `AActor*`
    against the Rust source). Fires before the view is built; location/rotation are writable.
  - **Fires at the main menu too** (menu scene has a live PlayerController; `*view_actor == this`
    there). Observed call rate can far exceed display fps at the uncapped menu (up to ~7800/s
    vs ~500 fps) - do not assume exactly one call per frame.
  - Detour convention: `__fastcall` with a dummy EDX slot (register/stack-identical to thiscall).
- RTTI class names observed in exe: `AVengeanceGameInfo`, `AShockPlayer`,
  `AShockPlayerController`, `APlayerController`, `APawn`, `AShockHUD`, `AHands`, `AWeapon`.

## Hook points (planned / active)

| Hook | Purpose | Status |
|---|---|---|
| `IDXGISwapChain::Present` (vtable, kiero-style dummy-device discovery) | frame boundary: XR pacing, overlay, mirror | skeleton in M0 |
| `IDXGISwapChain::ResizeBuffers` | RT cache invalidation | skeleton in M0 |
| `eventPlayerCalcView` | camera override (HMD pose, per-eye offsets) | **active** (DR-4: `game/bioshock1r/camera.cpp`, self-enabling MinHook) |
| Drain RVA 0x61CAE0 (+ flush 0x61D0F0) | DR-5 reentry probe telemetry | **command-gated** (session 5: `game/bioshock1r/scenedraw.cpp`; exists only after a `reentry hook` seam command - default runs stay unhooked). Drain re-entry refuted - see Scene-draw architecture. |
| Game-thread frame submit RVA 0x585AC0 | SequentialReentry stereo (double-submit with per-eye rot) | **next session's hook** - located via SetEvent caller sampler, byte-walked, unhooked |
| `AWeapon::GetPerfectFireStart` impl RVA 0x226840 (weapon vtable +0x304) and `UAttackAbility::GetPerfectFireStart` impl RVA 0x1BC220 | decoupled controller aim: the shot's origin (and, on the weapon path, the direction the engine then applies spread to) | **active, command-gated** (M6: `game/bioshock1r/aim.cpp`, `vraim on`; ability seam live-confirmed firing, origin substitution proven) |
| Damage-factory trace virtual (factory vtbl +0xEC, factory from 0x231E70) | the plasmid/trace DIRECTION - the one open piece of the fire flow | M6 next session (probe with `vraim scanimpl`) |
| `APawn::GetViewDirection` impl 0x3CBA10 / `AShockPlayer::GetViewPoint` impl 0x1E5E50 | candidate aim sources - RULED OUT live (never called during a shot) | investigated, not hooked |
| Console-command dispatcher (unknown - FName-chain on command strings) | execConsole one-liners | M5/M6 |
| XInputGetState (we ARE the proxy - but the STEAM OVERLAY code-hooks the export thunk and eats calls, so the real seam is the game's IAT slot RVA 0xBCF8E0 -> bridge wrapper) | synthetic gamepad | **active** (M5: core/input/xinput_bridge + game IAT hijack; see "Gamepad architecture") |
| UWindowsViewport::UpdateInput RVA 0x853D20 (driven, not hooked - the engine calls it in windowed mode only with UseController on) | engine consumes the synthetic pad | **active** (M5: game/bioshock1r/input_drive.cpp calls it when the engine has not for 0.1 s) |
| DINPUT8 / WM_* (DR-6 decides) | virtual mouse for gameswf menus | M5 |

## Config / ini facts

- `[Engine.Console]` `ConsoleKey=9` (Tab). Launch option `-allowconsole`. Mixed reports on
  newest builds - verify (see STATUS blockers).
- **FOV control - RESOLVED (2026-07-24): the remaster's "FOV" video option is the only real
  control.** Range **75-130** in the options UI; user-verified that applying it visibly changes
  the flat render. It is stored as **`HorizontalFOV`** in the ini's remaster settings section
  (the one ending in `SettingVersion=2`, alongside mouse/subtitle options), i.e. rendered hfov
  == that option, which is why everything measured ~100 (the stored value). Editing the ini
  value directly to 137 (out of UI range) neither rendered nor propagated - use the in-game
  option. `[Engine.RenderConfig] HorizontalFOVLock=True;` (trailing semicolon is shipped -
  preserve) + `bHorizontalFOVLock=True` are back at their stock True after the 07-24 unlock
  experiment (False made the PC+0xE0 field fully inert without enabling anything; backup
  `Bioshock.ini.bvr-bak-fovlock` remains next to the ini). ~~VR consequence: claimed fov must be
  set to the option's value by hand (manual claimed-FOV slider) until we can read the live
  settings object.~~ **RESOLVED 2026-07-24 (session 4): the live settings object is found**
  (`UShockUserSettings`, static root RVA 0x136AFA0, int32 HorizontalFOV at +0x8C - see the
  symbol table). The renderer consumes it per frame and accepts values beyond the 130 UI cap.
  Extra facts from the discovery: `HorizontalFOV` is an int property (bare `130` in the ini);
  the string "HorizontalFOV" appears NOWHERE in the exe image (property names live in script
  packages/heap); the options MENU keeps its own transient copies that die on screen close
  (freed-heap fill 0xFEFEFEFE observed mid-scan).
- **Main menu (2026-12-13, corrects the 2026-07-24 note)**: the stock menu runs on the near-empty map
  `Entry` over a looping Bink movie of the lighthouse; no level is live behind it. The mod loads the real
  level (section "The main menu over the live lighthouse"). `bHasSaves` in the ini is stale/unreliable (read False while a
  loadable save existed). Save-spawn is deterministic - loading the same save reproduces the
  same viewpoint, good for A/B screenshot comparisons.
- User config path **confirmed** (2026-07-23, generated on first launch):
  `%AppData%\Roaming\BioshockHD\Bioshock\` - `Bioshock.ini` (live engine ini, 25 KB),
  `User.ini` (bindings, 99 KB), `MEMORY\CurrentGame` (save data).
- `.debug` files in `ContentBaked\pc\System` are plaintext console scripts - a useful
  reference for the engine's command vocabulary (e.g. `stopmovie HUD`, `setres`, `STAT FPS`)
  that the console-command seam can target.

## Session 23 - crash-report forensics, build identification, thumbrest hardware

### Attributing an external crash report to a release (the method)

An external report ("v0.2.0 worked, newer ones crash at the menu or while loading")
arrived with a log and a minidump. The log banner said `bioshockvr 0.1.0 starting`,
which was useless: `BVR_VERSION` was a hand-edited `#define` that stayed "0.1.0" for
the v0.1.0, v0.2.0 AND v0.3.0 releases. Three independent methods identified the
build, and all three agreed on **v0.2.0**:

1. **PE TimeDateStamp of the shipped DLL.** The minidump's module list carries each
   module's `TimeDateStamp`. The reported `bioshockvr.dll` read 0x6A67E457 =
   2026-07-27 23:05:59 UTC, a byte-exact match for the v0.2.0 release asset. Per-release
   fingerprints (download the assets and read `e_lfanew + 8`):

   | Release | bytes | PE TimeDateStamp (UTC) | sha256 prefix |
   |---|---:|---|---|
   | v0.1.0 | 2,749,440 | 2026-07-27 19:55:13 | 8C071BAD24F7C872 |
   | v0.2.0 | 2,779,648 | 2026-07-27 23:05:59 | F96FC7A4D8A80E02 |
   | v0.3.0 | 2,830,848 | 2026-07-28 18:19:45 | D36EEDC8168A2EE0 |
   | v0.4.0 | 2,830,848 | 2026-07-29 00:26:50 | 82EF1971A1C46623 |

   Note v0.3.0 and v0.4.0 are the same SIZE - only hash or timestamp separates them.
2. **Banner exclusion.** "0.1.0" rules out v0.4.0 only (v0.4.0 is the first release whose
   banner is correct). Necessary but not sufficient.
3. **Feature fingerprint in the log.** `[b1r] APlayerWeapon scan:` is emitted
   unconditionally by every scan (`patterns.cpp`, the `%s scan:` line) and the resolver
   does not exist before v0.3.0. 25 s at the menu with ZERO such lines excludes v0.3.0
   and v0.4.0. Verified positively on this machine: a v0.4.0 menu boot logs exactly
   three of them before dormancy.

**Lesson, fixed in this session:** the version now comes from `project(... VERSION)` +
`git describe`, regenerated every build (`cmake/GenerateVersion.cmake`), and the mod logs
its own PE TimeDateStamp at startup. A report is now self-identifying.

### The reported crash (v0.2.0, external machine) - what the dump does and does not say

- `0xC0000005` with `ExceptionInformation[0] == 8`: a **DEP execute violation**. The CPU
  tried to FETCH an instruction from `0x2714FB00`, non-executable game heap. This is a
  different bug class from a null deref and the old crash log did not distinguish them.
- The memory captured around the faulting IP is engine data, not code: adjacent FName
  entries (`CountDownToHeartBeat`, `ResponsePending`) and an object whose vtable resolves
  by RTTI to **`FThreadLockStepExecution`**, holding pointers to two `FSynchronize`
  objects. So the target was a live engine sync object, reached as a function pointer.
- The faulting thread is **a game worker thread, not the game thread**. Frames:
  `BaseThreadInitThunk` -> runnable dispatch at `BioshockHD.exe+0x70CBDE` -> the
  `SetEvent`/`WaitForSingleObject` task loop at `BioshockHD.exe+0x7CCF40`, which
  virtual-calls queued `FSynchronize` tasks. **No bioshockvr.dll frame is on that stack**;
  all of the mod's CalcView and exec work runs on the game thread.
- Timing: the last CalcView heartbeat is 13 s before the fault, i.e. the game was mid
  level-load or transition - matching the reporter's "or while loading".
- The reported run had **no `[reentry]` lines at all**, so 1t/stereo were never armed.
  The session-23 watchdog bug below is therefore NOT this crash.
- **Ruled out: address-space exhaustion.** The report peaked at `PeakVirtualSize`
  1.88 GB, which reads alarming until you note the exe is LAA, so the ceiling is ~4 GB
  (confirmed live: `env: ... host LAA=yes (user address space 4095 MB)`). 46%, not a wall.
- **Not root-caused.** The dump was `MiniDumpNormal` - stacks and module list only, no
  heap and no data segments - so the contents of the smashed slot are unrecoverable.
  Fixed this session (see `crash.cpp`); a fresh report is required.

Environment of the report, for comparison with this dev machine: Win10 19045, 4 cores,
RTX 3070, Quest 2 over VirtualDesktopXR 1.0.10, backbuffer 3840x2160, with DisplayFusion's
`AppHook32` and the Steam overlay also injected. This machine: Win10 26200, 12 cores,
RTX 4060, 1920x1080. Resolution and core count are NOT reproduced locally.

### Thumbrest: what the hardware actually exposes

From `third_party/OpenXR-SDK/specification/registry/xr.xml` (authoritative, in-tree):

| Profile | thumbrest | trackpad |
|---|---|---|
| `oculus/touch_controller`, `meta/touch_plus_controller` (Quest 3) | `touch` | none |
| `meta/touch_pro_controller`, `facebook/touch_controller_pro` | `touch`, `force` | none |
| `htc/vive_controller` | none | `x`, `y`, `click`, `touch` |
| `valve/index_controller` | none | `x`, `y`, `touch`, `force` |

**The Quest 3 thumbrest is a single boolean.** No X, no Y - directional "flicks" on it are
impossible. Quest Pro adds analog `force`, which is pressure (1D), still not a direction.
The flick idea comes from TRACKPADS (Vive wand, Index), which do carry x/y. Any thumbrest
modifier is necessarily CROSS-HAND: a thumb cannot rest on the pad and push the adjacent
stick at the same time. UEVR uses it the same way, as a boolean modifier for DPad-shifting.

**Runtime support verified:** VDXR 1.0.10 reports it -
`xr-input: RIGHT thumbrest touch reported by the runtime` (2026-07-29, Quest 3).
Suggesting the two `/input/thumbrest/touch` bindings raised the action count 17 -> 19 with
no suggestion failure.

### Backbuffer aspect decides how much of the eye render is wasted

The XR eye swapchains are created at the game's backbuffer size, so the BACKBUFFER
ASPECT - a game video-settings choice, not a mod setting - determines the game hfov the
mod must request, and therefore how much of each rendered eye is inside the headset FOV.

The mod requests the hfov that covers the headset's vertical half-angle at the render
aspect: `tan(hfov/2) = tan(vHalf) * aspect`. Measured, Quest 2 half-angles h=49 v=50:

| backbuffer | aspect | requested hfov | horizontal actually visible |
|---|---:|---:|---:|
| 3840x2160 | 1.778 | 129.5 deg | `tan(49)/tan(64.7)` = **54%** |
| 2750x2850 | 0.965 | 98.0 deg | ~100% |

So 4K 16:9 renders 8.3 MPx of which ~4.5 MPx is discarded, while a near-square
2750x2850 renders 7.8 MPx that nearly all lands in the lens - fewer pixels, sharper
result, higher frame rate. Confirmed independently by an external tester who found
2700x2700 both sharper and faster than 4K before we had the explanation.

**Guidance for users: match the game resolution to the headset's per-eye aspect
(near square for Quest), do not just raise it to 4K.** The `xr: headset fov half-angles
... -> game hfov N deg (aspect A)` startup line reports A; the closer to 1.0, the better.

### Session 23 addendum - the second crash class (external, v0.4.0) and the resize churn

A second dump from the external machine is a DIFFERENT crash from the v0.2.0 one:
main thread, `eip/ecx/esi = 0xDEDEDEDE` (freed-memory poison), 22 stack frames of
`virtualdesktop-openxr-32.dll -> d3d11.dll` and no game or mod frame - a use-after-free
of a D3D11 object the OpenXR runtime still held. The dump's timestamp PREDATES the log
sent with it (the log is from the relaunch), so the crashing run's log is lost - exactly
the trap `bioshockvr.prev.log` now closes.

Evidence from the surviving logs of that machine:

- **Mid-session same-size ResizeBuffers is real**: 7 s after FOCUSED, 3840x2160 ->
  3840x2160, and `vr::on_resize()` destroyed and recreated all three XR swapchains
  inline for a no-op resize. Guarded now (same-size resizes keep the swapchains; the
  backbuffer-derived views still release unconditionally because DXGI fails the game's
  ResizeBuffers while references are held).
- **The `windowed` flag is not load-bearing**: one run reported `windowed=0` (DXGI
  `GetDesc().Windowed` at first Present) but the tester runs non-fullscreen, and both
  runs that produced dumps were `windowed=1`. Candidates for the flag on that one run:
  the game's own Fullscreen video setting, or DisplayFusion's window management
  (`AppHook32` is injected in that process). Fullscreen is NOT the discriminator.
- **Pacing oscillation**: CalcView rate flips between ~90/s (headset-paced) and
  6000-7000/s (unpaced) in multi-second blocks on that machine - xrWaitFrame pacing is
  repeatedly lost and regained, matching the tester's "connecting sometimes takes over a
  minute". Unexplained; worth instrumenting if crashes persist after the resize guard.
- **The "v0.2.0 works" premise is dead**: their first dump IS a v0.2.0 crash (worker
  thread, FSynchronize dispatch, 25 s into the menu). All four releases crash on that
  machine; v0.2.0 got luckier runs. There may be no version regression at all.

Still open: defer swapchain destruction on REAL size changes to a safe point in the
frame loop (never between xrBeginFrame/xrEndFrame); the pacing oscillation.

## Session 27 - the object scanner was the freeze, and probably the crash

A third report from the same external machine (`bvr_20260729_163118.dmp` + log, v0.4.1)
crashed at the MAIN MENU 85 s in with `0xC0000374` (STATUS_HEAP_CORRUPTION) raised from
ntdll's heap-verification path: whole stack in ntdll, `fault addr 0`, tid 4072. A heap
fail-fast always reports the allocator operation that NOTICED, never the write that did
the damage, so there is no mod frame on that stack by construction. The log, though,
identifies the object scanner as the only mod machinery active in that window.

### The region filter admitted thread stacks, and the sweep matched its own argument

`region_scannable` accepted `MEM_COMMIT | MEM_PRIVATE | PAGE_READWRITE` under a comment
saying "the object lives on the heap". That filter excludes `MEM_IMAGE` and `MEM_MAPPED`;
it does NOT exclude stacks, TEBs or PEBs, which are all exactly
`MEM_PRIVATE | PAGE_READWRITE`. Every thread stack in the process was therefore swept.

The two false positives in the log prove the mechanism exactly:

```
[b1r] UShockUserSettings vtable match @ 00D3F1B0 HorizontalFOV=643373088
[b1r] UShockUserSettings vtable match @ 00D3F1F0 HorizontalFOV=1444230
crash: eip=76F86F73 esp=00D3F230 ebp=00D3F268
```

Both are 0x40 apart and sit 0x40 to 0x80 BELOW the crashing thread's esp. The old
`scan_region` took eight arguments, so `wantVtable` - the value being searched for - was
pushed onto the scanning thread's own stack on every call, and nested frames held a
second copy. **The sweep was finding its own argument spill.** The shape had been noted
three times before (STATUS sessions 18 and 22, bioshock2 ENGINE_NOTES) as a curiosity for
the per-callsite accept filter to reject, never as a safety problem. `value_scan.cpp` had
carried self-match hygiene since it was written; the vtable scanner never did.

### Two predicates were guarding three unguarded writes

The entire identity test was `dword0 == imageBase + 0xDA3878` plus `int32 at +0x8C` in
`[40,170]`. `is_memory_valid` checks page protection only, so it cannot distinguish a live
allocation from a freed block or a stack slot. And the consumer WRITES: three sites (the
CalcView FOV write, its restore, and the scenedraw stale-restore) poked an int32 at
`+0x8C` with no SEH and no ownership check.

The leading explanation for the `0xC0000374`, consistent with every detail including tid
4072 being the scanning thread: a freed UShockUserSettings-shaped block keeps its vtable
dword until the allocator reuses it, the cache revalidation kept calling it valid, and an
int32 written into it smashed free-list bookkeeping. Two related paths: a stack slot whose
`+0x8C` happened to fall in `[40,170]` would have been accepted and written every
CalcView, and `g_savedGameFov` captured from object A could be restored into object B
after a re-scan.

### The freeze was the same code, measured

One UShockUserSettings pass in that log spans 16:30:07.804 to 16:30:10.896 - over 3 s of
blocked game thread, inside `eventPlayerCalcView`. Across each APlayerWeapon pass the
camera heartbeat drops from ~90 to 16 calls/s. Cost per futile pass had already been
measured at 1-4 s (STATUS session 18).

Why it kept happening despite the session-22 fix:

- `hfov_option_ptr` had a 2000 ms rate limit and **no backoff and no dormancy at all**.
- The weapon resolver's dormancy was a caller-local `static uint32_t nullResolves` that
  **any single momentary success zeroed**. `weapon_valid()` is two chained vtable compares
  on memory the mod does not own, so a stack slot or a churning heap block satisfies it
  transiently, the counter resets, and the walks resume. That is the ~3 s cadence in the
  log.
- `aim.cpp`'s comment "no cutscene/menu heap scans" was false: its `g_gameplayView`
  deliberately counts the menu attract scene as gameplay, which is how full 4 GB walks
  came to run at the main menu - the exact window this tester dies in.

### What replaced it

`core/hooks/heap_scan.{h,cpp}`, game-agnostic:

- **Thread stacks, TEBs and PEBs excluded exactly.** Once per pass every thread is
  enumerated (`Thread32First` plus `NtQueryInformationThread` -> `TebBaseAddress` ->
  `NT_TIB.StackBase/StackLimit`), the whole stack ALLOCATION is excluded rather than just
  its committed part, and the current thread is added unconditionally. A
  guard-page-below probe is a second line for a thread that could not be opened, and
  threads we failed to query are counted and logged rather than silently swept.
- **The needle is never a live value.** The comparison is
  `(*p ^ mask) == (needle ^ mask)`, so the raw vtable address does not exist in the
  sweep's frame at all.
- **A live-heap fast path first.** `heap_blocks()` walks the BUSY blocks of every process
  heap under `HeapLock`, testing only blocks large enough to hold the object and probing a
  few aligned offsets to allow for an allocator header. Two wins: tens of milliseconds
  instead of seconds, and HeapWalk only reports ALLOCATED blocks, so a freed block cannot
  be handed to a caller that is about to write to it. `HeapUnlock` runs on the fault path
  too - a fault escaping with a heap lock held would wedge that heap for the life of the
  process.
- **The region sweep survives only as a sliced fallback**, for an engine that allocates
  from its own VirtualAlloc'd pools. 4 ms wall-clock budget per slice, resumable from a
  saved cursor, so no single call can stall a frame.
- **No logging or allocation inside the SEH guard.** MSVC under `/EHsc` does not run C++
  destructors during SEH unwinding, so a fault taken while the log mutex was held left it
  held for the life of the process - a silent-freeze class that was live in every accept
  filter that logged. Candidates, plus four diagnostic ints each, are recorded into a POD
  array and formatted after the guard returns.

Per-game policy in `patterns.cpp`:

- **UObject corroboration.** `object_class_name()` already walked
  `obj -> +0x30 UClass* -> UClass vtable identity -> +0x28 FName index -> GNames` with
  every step validated. Requiring a non-null result is a far stronger test than the vtable
  dword alone. Deliberately NOT compared against an expected name - the live instance
  could be a subclass, and rejecting it would silently disable FOV control - so the
  resolved name is logged instead, and tightening it later is one line backed by real data.
- **The FOV plausibility window narrowed to the options UI's own 75-130**, from 40-170.
- **A structural dormancy latch** for both scanners, backported from bioshock2r: a success
  clears the miss COUNT, only an explicit `hfov_scan_rearm()` or
  `aim::weapon_scan_rearm()` clears dormancy. Both are called from the one event that
  plausibly created what they were looking for - the gameplay-view transition in
  `CalcViewDetour`.
- **The weapon scan gate moved to the strict `body::is_gameplay_view`**, so it cannot run
  at the menu.
- **Fail closed on ambiguity**: more than one accepted candidate refuses to bind at all.

### Diagnostics that were actively misleading

`accept_weapon` returns `false` on every path and communicates through
`WeaponScanCtx::best`, which was never logged. So
`APlayerWeapon scan: 1 vtable match(es), chosen=00000000` was **unconditional and
structurally meaningless** - an external log could not say whether the resolver had
succeeded or failed. It now reports the real outcome (ATTACHED to the rig / nearest to the
gun spot / NONE), and the summary line carries the path taken, elapsed ms, slices,
heaps/blocks walked and the exclusion-span count.

### Also hardened here

`resolve_skel` bounded the bone count at 128 but never checked that `count * sizeof(Qts)`
bytes were actually readable behind the array pointer, so a plausible count paired with a
bad pointer was a multi-kilobyte write into whatever followed. The SEH guard on `write_n`
made that survivable, not correct; the span is now validated before the pair is trusted.

### Measured: where each object actually lives

From a boot-to-gameplay run with the new scanner (12-core machine, 1920x1080, no headset):

| object | found by | cost | matches |
|---|---|---|---|
| `UShockUserSettings` | **live-heap path**, block prefix | **62 ms**, 271k blocks over 10 heaps | 1, accepted, class `ShockUserSettings` (FName index 2137) |
| `APlayerWeapon` | region sweep only | 3773 ms of work over **888 slices** | 4, none accepted |

So the settings singleton IS a Win32 heap allocation near its block start, and the fast
path resolves it two orders of magnitude quicker than the old blocking walk. Engine ACTORS
are not found in a heap-block prefix - either they sit deeper in their block or they come
from a pool `HeapWalk` does not describe. The block probe prefix was widened from 64 to 256
bytes to give the first case a chance; if actor scans still fall through to the sweep, the
remaining option is enumerating `GObjObjects` (not yet derived), which would retire object
scanning altogether.

The important part is that the sweep's 3.8 s of work no longer arrives as a 3.8 s stall:
across all 888 slices the camera heartbeat held 1600-2100 calls/s with no dip.

### `SETRES` through the viewport Exec seam FAULTS - do not ship a live resolution change on it

> **RESOLVED 2026-12-13**: the seam passed the viewport where `UWindowsViewport::Exec` takes its FExec subobject at viewport+0x44.
> See "2026-12-13 - the viewport Exec takes the FExec subobject" at the end of this file.

Measured directly, in gameplay, with the seam that already handles `set ...` successfully:

```
[b1r] exec fault: eip=106B2353 (exe+0x4C2353) fault-addr=000099DA
[b1r] viewport exec FAULTED on 'setres 1400x1400w' (SEH caught ...)
```

A near-null dereference deep inside the engine's own Exec chain, and no `ResizeBuffers`
followed, so the resolution change never began. Notes:

- The stack stayed BALANCED (the new esp check did not fire), so this is not the
  FOutputDevice stub's argument-count hazard. `set ShockPlayer ...` through the same
  machinery works on every run, so the seam itself is sound - something specific to
  `SETRES` is unhappy, most likely wanting a real output device or a different `this`.
- `patterns.h` has advertised `UWindowsViewport::Exec` as handling `SETRES`/
  `TOGGLEFULLSCREEN` since it was derived. Nothing had ever actually called it. It is now
  measured, and the answer is no.
- Consequence for the resolution work: the persistence lane (writing the game's own
  `Bioshock.ini` viewport keys before launch) is the PRIMARY mechanism, not the fallback.
  A live in-session change stays unavailable until this fault is root-caused.
- This is also the first real exercise of the exec failure latch: the fault disabled the
  seam for the session with one clear line, instead of being retried every 15 s.

### RETRACTED - the "Hor+ with a fixed vertical" law below is NOT established

> **RESOLVED in session 28 - see "Session 28: two lenses, and the one the watch was reading"
> at the end of this file.** Both readings in the table below were real, fresh and correct
> measurements *of different lenses*: the frame carries a world lens AND a foreground lens, and
> off 16:9 they differ by `(16/9)*(h/w)`. `2.1445` is the world lens at 1:1 option 130 and
> `1.2063` is the foreground lens at the same moment. Staleness was never the explanation. The
> retraction was right to refuse the law; the session-27 un-retraction was wrong; the ORIGINAL
> assumption (option is a true horizontal) is what the world pass actually does.

**Read this before acting on the section that follows.** A third reading contradicts it. Same
backbuffer (2048x2048), same `option=130`, two different results:

| sample | rendered tanH | tanV | age |
|---|---:|---:|---|
| in gameplay, right after boot | 1.2063 | 1.2063 | 16 ms (fresh) |
| later, same session | **2.1445** | **2.1445** | 9016 ms (STALE) |

`2.1445 = tan(65)` exactly, which is what the ORIGINAL assumption predicts (option is a true
horizontal, vertical follows aspect). So the rendered projection is not a clean function of
(option, aspect) - something else varies between samples, and the 9 s stale age means the
second one may not be a gameplay world draw at all.

The law below was derived from a single pair of readings and does not survive the third. The
code changes it motivated (submission claim, suggested-option formula, and the fov-mismatch
verdict) were written, built, and then **reverted unbuilt-upon** rather than shipping a
plausible-but-unproven formula into the submission path - the mismatch verdict in particular
feeds `vr::cinematic_active()`, so getting it wrong drops normal gameplay onto the big-screen
quad.

What went wrong methodologically: every sample was taken through `fovaudit live`, whose value
can be stale, and the state at sample time (gameplay world draw vs menu vs scripted camera)
was not pinned. A correct measurement needs the sample age checked (<500 ms), the view state
confirmed as strict gameplay, and - crucially - a LIVE XR SESSION, because the submitted side
of the comparison does not exist flat (`swap=0x0`, `submitted tanH=0.000000`). Flat testing
cannot close this one.

Keep from below: the ini lane and the square-backbuffer results are independently verified and
stand. The pixel-efficiency arithmetic stands. The FOV law does not.

### UNPROVEN (see retraction above): the world lens is Hor+ with a fixed vertical

Two `fovaudit live` readings of the rendered projection, same `option=130`, different
backbuffer, taken through the ini lane below:

| backbuffer | aspect | rendered tanH | rendered tanV |
|---|---:|---:|---:|
| 1920x1080 | 1.7778 | 2.1445 | 1.2063 |
| 2048x2048 | 1.0000 | **1.2063** | **1.2063** |

**The vertical did not move. The horizontal collapsed.** So the law is the OPPOSITE of what
this project and BioVRDev both assumed:

```
tanV = tan(option/2) * 9/16     <- the option is a 16:9-REFERENCED horizontal, and what the
                                   engine actually derives from it is the VERTICAL
tanH = tanV * (live aspect)     <- horizontal follows the window. Hor+.
```

Both rows fit exactly: `tan(65) * 9/16 = 1.2063`, and `1.2063 * 1.7778 = 2.1445`. At 16:9 the
two conventions coincide (`tanH == tan(option/2)`), which is why this went unnoticed through
every session so far - every measurement had been taken at 16:9.

Cross-check against the other mod's independently measured table: BioVRDev record
`GameFovDegrees=100 -> 100.0h / 67.7v` at 16:9, and `tan(50)*9/16 = 0.6703 ->
2*atan(0.6703) = 68.4 deg` vertical, `0.6703*16/9 = tan(50)` horizontal. Their numbers are
this law, not the one their spec reasons with.

**Consequence 1 - our submitted claim is wrong at any non-16:9 aspect.** Submission takes
`hfovDeg` from the option readback and derives `halfV = atan(tan(halfH) * swapH/swapW)`
(openxr_runtime.cpp). At 16:9 that reproduces the render exactly. At 1:1 it claims 130x130
against a rendered 100.7x100.7 - a 1.78x horizontal stretch for the compositor to
reproject, i.e. the yaw-warp signature. The mod already detects it: that run logged
`mismatch=1`. The fix is to build the claim from the measured law
(`tanV = tan(option/2)*9/16`, `tanH = tanV*aspect`) instead of assuming the option is a true
horizontal.

**Consequence 2 - "render square and keep FOV 100" under-shoots badly.** At 1440x1440 with
option 100 the engine renders ~68x68 deg, not 100x100. That advice appears in BioVRDev's
SPEC and is contradicted by their own table.

**Consequence 3 - the pinned 130 is accidentally correct at square aspect.** Solving
`tan(option/2)*9/16*a = tan(H/2)` for `H=100, a=1.0` gives `option = 129.5`, which is what
VR PRESET 1 already writes (capped at the engine UI's 130). So at a square resolution the
shipped config renders ~100.7x100.7 - very nearly the ideal for a Quest-class eye. No FOV
policy change is needed there; the claim is the bug, not the render.

### The ini lane works, and the engine honours a square backbuffer

`%APPDATA%\BioshockHD\Bioshock\Bioshock.ini`, section `[WinDrv.WindowsClient]`. ANSI, CRLF.

**FOUR sections carry the same viewport key names** - the PC driver at line 429 plus
`[XeDrv.XenonClient]` (468), `[DurangoDrv.DurangoClient]` (500) and `[OrbisDrv.OrbisClient]`
(532). A key replacement that is not section-scoped writes a console driver section and looks
like it succeeded. Every write in `game_ini.cpp` is scoped to the PC section, writes BOTH the
windowed and fullscreen pairs (UE2 reads whichever mode it starts in), backs up once to
`.bvr-bak-res`, writes via temp + `ReplaceFileW`, and re-reads to verify.

Verified end to end: `vrres 2048x2048` -> `viewport set to 2048x2048 ... verified` -> relaunch
-> `first Present: backbuffer 2048x2048`. The engine accepts a non-display-mode square size in
windowed mode without complaint.

Two caveats. The write survived process exit in testing, but the harness hard-kills the
process, which skips the game's orderly `SaveConfig` - whether a clean quit through the menu
clobbers it is NOT yet tested. And `HorizontalFOV=130` currently sits in the shipped user ini,
which is the mod's own live FOV write having been saved by the game at some earlier exit.

A user datapoint that corroborates the whole thesis, independently: on a Dream Air they found
their runtime's own resolution slider did nothing (it cannot - nothing in the mod reads
`recommendedImageRect`), and editing this file to 7680x4320 made the image "super crisp". At
our 130 option and 16:9, only about 4120x4270 of that 7680x4320 falls inside a ~49x50 deg
eye: 17.6 MP useful out of 33.2 MP rendered, ~53% efficiency, matching the ~54% figure
already recorded above. The same sharpness is available near-square for ~18 MP. It also caps
how aggressively a derived target may clamp: 33 MP is a resolution a real user is happily
running, so any total-pixel ceiling must be generous and overridable.

**Startup check (2026-12-15, issue #29).** The mod's init thread reaches this file before the
engine reads it, so a write from `Bioshock1RAdapter::init` takes effect in the SAME launch.
Measured in the simulator on the Legacy Edition exe: the ini set to `StartupFullscreen=True` at
2560x1440, `game_ini::startup_fix()` ran 12 ms after the log opened and rewrote it, and the first
Present read `backbuffer 3024x3024, windowed=1`. The game also rewrites the viewport keys at exit
with its live size: after the live resize to 3012x3122 the file read windowed 3012x3122. So the
check runs at every launch: windowed, and the size the live resize last confirmed
(`%LOCALAPPDATA%\BioshockVR\render-size.ini`, 3024x3024 before the first). A read-only file is
left alone and logged; with it the game started fullscreen at 2560x1440 and the live resize still
reached 3012x3122 in the simulator.
`-vrres WxH` on the command line (2026-12-17) sets the size for that launch only and remembers
nothing, so the next normal launch starts at its own size; `tools/xrsim-launch.ps1` passes
`-vrres 1024x1024` (its `-RenderSize`; `""` leaves it out), since a test run needs no headset-sized render.
Simulator on the Mac, VRTest, 30 s each: GPU 76-79% at 3024x3024 against 37-42% at 1024x1024, game CPU 244-251% against 220-222%; the next launch without the flag started at 3024x3024 again.

**`WindowDisplayMode` is a second fullscreen switch** (same `[WinDrv.WindowsClient]` section; the
options menu's display mode, in the order `PCOptionsData` lists them: 0 windowed, 1 borderless
fullscreen, 2 fullscreen; absent in a file the menu never saved). At 1 the engine creates the
window at the ini size and windowed, then about 0.5 s after the first Present re-sizes it to the
desktop (3840x2160 here), sets the viewport's fullscreen flag (`flags 0x11`), so the live SetRes
asks for fullscreen and is NOT TAKEN, and at exit saves `StartupFullscreen=True` with the desktop
size. This is issue #29's log exactly (`3840x2160, windowed=1`). The startup check sets it to 0
along with `StartupFullscreen=False`; measured: windowed 3024x3024, then `flags 0x10` and the live
resize CONFIRMED.

## 2026-12-11 (evening) - the Legacy hotfix build, and the viewport fields the port missed

- **Hotfix build accepted.** See the build reference line at the top: all 66 RVAs are unchanged.
- **UWindowsViewport moved +4 from +0xA4 on (Legacy Edition).** Every resize since the port was refused: the
  viewport's +0xA4 now holds a `UInput` object (RTTI `.?AVUInput@@`, vtable +0x1194E40), not the render device.
  Byte-comparing the window procedure's WM_SIZE path (2022 file offset of `F6 C2 90 74 7B 83 FE 01`, and the same
  bytes in the new exe) shows every viewport field there moved by +4:
  - `cmp [edi+0xA4],0` became `+0xA8` (the device);
  - the fullscreen flag word `+0x20C` became `+0x210`;
  - the reentry counter `+0x208` became `+0x20C`;
  - `+0x1F8` and `+0x228..+0x234` moved likewise.
  The alternate-fullscreen word (+0xFC) was not found referenced in the compared code, so +0x100 is inferred.
  With the new offsets the simulator logged `[resize] engine SetRes ... SetRes returned 1` and then
  `CONFIRMED: the backbuffer is 1376x1472`. The fields below +0xA4 that the mod reads are unaffected:
  PlayerController at +0x48, the FExec subobject at +0x44, and the client viewport array.
- **The mod's `exec` seam fault** (`viewport exec FAULTED`, exe+0x4F1BF4) is not this shift: see "2026-12-13 - the viewport
  Exec takes the FExec subobject" below.
- **The EVE hypo chain** (script corpus, 2026-12-11): `ShockPlayerController.InjectBioAmmo` ->
  `ShockPlayer.UseHypoByClassName('BioAmmoHypo')` -> `InventoryManager.UseItem` -> the hypo's use ->
  `ShockPlayer.BeginInjectingEveHypo(hypo)` (`CurrentHypo = hypo`; `GetHands().UseBioAmmoHypo()`, which is
  `ExecuteStateTransition('UseEveHypo')`) -> Hands state `InjectingEve` (the `Eve_ArmJab` clip and the hypo tool's
  clip) -> `Hands.OnCompletedInjectingEve` -> `ShockPlayer.OnCompletedInjectingEve` -> `CurrentHypo.FinishedUsing`,
  which fills the EVE. With the game's hands holding a gun, their 'UseEveHypo' transition goes nowhere. Running it on
  the second hands, after `UseHypoByClassName` has set `CurrentHypo`, completes the chain: EVE went 0 -> 35 in the
  simulator.

## 2026-12-13 - the viewport Exec takes the FExec subobject (viewport+0x44)

`exec <command>` faulted at exe+0x4F1BF4, and `setres` on the 2022 build at exe+0x4C2353.
Both are inside the base Exec that the viewport Exec calls first (+0x4F1BC0, then +0x4C2340), so the Legacy relink did not cause it.

- Derivation (Ghidra headless decompile of +0x4F1BF4 and +0x843AB0): `UWindowsViewport::Exec` (+0x843AB0) is only referenced from the vtable slot at +0x11C2324 and reads the viewport at `this-0x44`.
  The base it calls first (+0x4F1BC0) reads `this+4` as the PlayerController (viewport+0x48) and `this+0x60` as the `UInput` (viewport+0xA4).
  So `this` is the FExec subobject at viewport+0x44, as `UGameEngine::Exec` takes the one at engine+0x40.
  The seam passed the viewport itself.
- `UWindowsClient::Exec` (+0x842320) compares `*this` with `UWindowsClient::vftable`: it takes the plain client.
- Simulator, with `kViewportExecThisOffset`: `getcurrentres`, `set ...` and `stat fps` are handled, an unknown command comes back unhandled, and `setres 1400x1400w` resized the backbuffer with no fault.
- `setres` also writes the new size to the game's `Bioshock.ini` (`WindowedViewportX/Y`), so it outlives the session.
