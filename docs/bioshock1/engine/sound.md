# BS1 engine notes - Sound

Part of the BS1 reverse-engineering knowledge base; [`../ENGINE_NOTES.md`](../ENGINE_NOTES.md) is the index.
Sections keep the order they had in `ENGINE_NOTES.md`; RVAs in sections older than the Legacy Edition port are 2022 RVAs (see [`build-and-port.md`](build-and-port.md)).
A new finding goes into the section it belongs to, or a new section in the file that fits.

## 2026-10-21 - Effect events: AActor::TriggerEffectEvent, and the gun sound engine

**Where every effect event goes** (`tools\ida\se1_effect_event.py`, static). Actor's native function table
holds `{name, exec thunk, 0}` entries; `intAActorexecTriggerEffectEvent` sits at RVA 0x11BB6AC and its thunk
pointer (+4) is written at startup by a static initializer (RVA 0x3AE2A: `mov [0x11BB6B0], sub @ RVA
0x37B910`). The thunk unpacks the script's 13 parameters and calls the actor's **vtable +0x290** (RVA 0x37BB4B
`call [eax+290h]`), thiscall with 12 dwords: the EffectEvent FName by value (index, number), Other, Material,
FVector*, FRotator*, PlayOnOther, QueryOnly, Observer, the ReferenceTag FName by value, EffectEventInfo;
bool in eax (`patterns.h kActorTriggerEffectEventVtbl`). Animation cues reach the same virtual. The mod hooks
the function the hands actor's slot points at (MinHook on the code, so every actor sharing it is covered),
refusing a slot outside the game's image (`[sound] the gun sound engine is on: ... RVA 0x...`).

**What the sounds are.** A gun's action sounds are EventResponse_SoundEffectsSubsystem objects named
`<class><event>` in the map packages: `HandsPumpShotgun`, `HandsShotgunReloadEnd` (+ ammo variants),
`HandsShotgunReloadLoop`, `HandsShotgunReloadStart`, `HandsReloadShotgun`, `HandsFidgetShotgunSound`,
`HandsEquipShotgun(Sound)`. The hands' SharedSkeletonAnimationMetadata objects do not hold the cue times; the
cues are inside the Havok animation data. So the times are not read offline: the engine LOGS each event as it
fires on the hands or the gun in hand (`[sound] event <name> on the hands|weapon`, 150 ms de-duplicated).

**The sound engine** (`sound_engine.h`). While a gun's manual reload is on, its action events in the mute
table are dropped when a clip fires them (`- MUTED`), and the mod fires them itself at the player's action
(`[sound] played ...`). Shotgun: PumpShotgun and ShotgunReloadEnd muted; PumpShotgun played as each pump's
back stroke begins (between shots, the reload's last pump, a dry cock). The Tommy Gun and pistol are logged
only, their tables to be read from a run's log.

**The split-second tilt** (the 12:53 recording): the drawn gun hand turned 70-79 deg in one frame as the grip
came up mid-reload while the game's own wrist moved 0.3 deg - the two-handed aim, which (the shotgun's hold
never letting go by distance) had turned the gun toward a free hand 20-25 cm off the pump, snapping back on
release. A distance fade of the aim (whole within 15 cm, none past 30) was tried and REMOVED the same day: pulling
the gun away read as the grip letting go, and the shotgun's rule is that only releasing grip ends the hold.
The lift on the last shell (a ~12 deg pitch-up over ~150 ms with gun-in-hand constant) is still unexplained; the
pose recording now carries an `aim <hold weight> <aim turn deg> <hand distance cm> <gun motion>` line per frame
so the next recording says which layer turns the gun.

**Dry fire.** PlayerWeapon fires `TriggerEffectEvent('DryFiring',,,,,,,, CurrentAmmoSelection.Name)` on the weapon
for an empty pull (corpus, PlayerWeapon.uc); a pull the shotgun's manual reload zeroes never gets there. The
engine plays DryFiring on the weapon, with the ammunition object's name as the ReferenceTag, for each pull the
shotgun refuses (reloading, waiting to be cocked, a pump waiting).

**The Tommy Gun's bolt** ("the tommy gun slide sound"): the bolt-home Play phase started at 2.244 s, the stroke
leaving the clip at 2.20; a phase's start is set, not played, so the cue in those 44 ms never fired. It starts at
2.20 now.

That was not it: the 19:12 run's log has NO effect event at all through a Tommy reload. The Tommy's reload is
one sound, `HandsReloadTommy` (+ `_ammoAP`/`_ammoFrost` variants), cued at the clip's start - which the manual
reload never plays from - so none of it played.

## 2026-10-21 - The guns' sounds are whole actions; parts of them through FMOD

**Where the sounds are.** BS1's weapon sounds are `Sound` objects inside the map packages (UModel `-list`:
`weapons_shotgun_pump_01`, `weapons_shotgun_reloadEndwav`, `weapons_tommy_reload_01`, ...), not in the
`Sounds_Windows\*.fsb` banks (those hold streamed ambience, music and voice - FSB5, FMOD's own). UModel
`-export -game=bio -sounds` writes a Sound's data as `.unk`: an MP3 (an `Info` frame, 64 kbps, 44.1 kHz mono).
`toolssb-probe.ps1 -File` decodes it with the game's own fmodex.dll and prints its loudness over time.

| Sound | Length | Parts (loudness, dB, the steps between) |
|---|---|---|
| `weapons_shotgun_pump_01` (PumpShotgun, the rack between shots) | 0.40 s | a click at 63 ms, the slam 93-135 ms: both strokes in 35 ms, not separable |
| `weapons_shotgun_reloadEndwav` (ShotgunReloadEnd) | 0.84 s | shell click 80; BACK 140-300 (peak 240); a gap to -35 dB at 300-320; FORWARD 340-560 (slam 460) |
| `weapons_tommy_reload_01` (ReloadTommy) | 2.35 s | drum out 0-520; drum in 880-1540; bolt 1850-2330 (back ~1900, home ~2050) |

**Parts** (`sound_engine::play_part`). The game plays through FMOD Ex's C++ API (its imports:
`System::playSound`, `Channel::setPosition`/`getPosition`/`stop`, ...). The mod hooks `System::playSound` (the
fmodex.dll export, MinHook): while the mod fires an event for a part, the channel it starts for that sound is moved
to the part's start (`setPosition`, ms) and stopped at its end (polled each tick). Every sound an event on the
hands or the gun plays is logged (`[sound] <event> plays <sound>`), so which file an event plays is read off a
run. The shotgun's strokes play the reload end's sound, back 130-310 ms as the back stroke begins and forward
310 ms to its end as the forward stroke begins (without the hook: the whole PumpShotgun on the back stroke, as
before). The Tommy's parts play as the drum comes out (or drops), as the new drum seats, and as the bolt is
racked back. The mapping from event to file (HandsShotgunReloadEnd -> reloadEndwav, HandsReloadTommy ->
reload_01) is by name and unverified until a run logs it; a wrong one says `does not play it` and falls back.

**The lift when the shotgun runs dry, found** (the 19:12 recording with its `aim` line). Frames 2831-2835: the
last shot's Fire clip ends, the hands go to `EmptyFidgetShotgun`, and the two-handed aim's turn dips 22 -> 12 ->
22 deg over 150 ms with the hold weight 1 and the gun's own motion 0. The shotgun's front-hand anchor was
re-latched from every idle frame while held, and the empty idle's first frames take the hand off the pump. It is
now latched only from an idle that is not `EmptyFidget*`. (The same recording's 0.9 s, 33 deg rise at frames
2928-2947 turned the drawn hand with it - the controller, not the mod.)

**The reload button and the empty shotgun** (19:15 in the log). X with the shotgun empty reached the game:
`DryReloading` (no rounds of that ammunition), then the game switched ammunition and began its own reload, which
the manual reload adopted and held for a shell the player never fetched - fire blocked until a weapon switch.
X is now never the game's on any gun the hands reload. And a reload waiting for the free hand (an empty gun's)
claims its grip only at the part it waits on (`Machine::hand_free`): elsewhere the squeeze hands the gun over or
takes the two-handed grip.

**Correction, the 20:18 run.** FMOD's `Sound::getName` returns `(null)` for every sound the game plays: it makes
them from memory, without names. Matching parts by file name failed every time, so each event played whole, the
shotgun's two strokes as two full cocks. A part is now matched to the first sound its event starts (an event plays
one), and its length (`Sound::getLength`) is logged to say which file it was. The stroke parts play as each stroke
ENDS (back home, then forward home): that run detected the back stroke only 34 ms before the forward one.

**The mirror axis, mid-reload.** The gun's sideways axis for the left-hand mirror was latched from the first
mirrored frame. Handed over during a shotgun reload, the reload clip had the gun turned, and Z (0.72 along the
mirror's normal) won over Y: the gun upside down until the weapon changed. The axis is now read from the gun held
at rest (the hands idling) in either hand; a frame not at rest only decides it provisionally, until one is.

**A Tommy Gun left without its drum** (switched away at the pouch step) had its drum shown again by the reload's
end. It now stays without one (`HideAmmoModel` while in hand, fire refused with the dry click), and its reload is
begun again at rest; the machine adopts it at the pouch (`Input::magOut`) instead of dropping another drum.

**Correction, the 20:35 run: the timelines were 400 ms off.** `fsb-probe env` reads with `Sound::readData` on an
open-only stream, and on both MP3s it returned ~392 ms less audio than the sound holds (3109 of 3500 ms, 2403 of
2795), missing the START: every cut point placed from it was 400 ms early. `fsb-probe pcm` makes the sound a
decompressed sample with FMOD's exact length (`FMOD_ACCURATETIME`) and reads it whole with `Sound::lock`;
`fsb-probe seek` shows a channel's ms position maps 1:1 onto that decoded audio in every creation mode (sample,
compressed sample, stream). The game's sounds report the Xing-header length (3552 ms, 2847 ms), not the exact one.

| Sound | Corrected parts (ms, `pcm` timeline) |
|---|---|
| `weapons_shotgun_reloadEndwav` | click 280-300; shell 480; BACK 540-680 (clack 600-660); dip 700-720; FORWARD 740-900 (slam 840-860) |
| `weapons_tommy_reload_01` | drum release and pull 50-500; drum in 1275-1925; bolt 2225-2700 (back ~2350, home ~2450) |

**The upside-down shotgun, found** (the 20:36 recording, frame 448). The mirror's axis was right (Y, read at
rest); the gun's up axis still went from +0.80 to -0.99 at the hand-over. The shotgun's gun-in-hand rest (sockets
43/44 against the gun hand's wrist, re-applied through every clip but a shot) was latched from the RIGHT hand at
idle and applied, mirrored, to the left wrist: that hold turned over, not mirrored. It, the two-handed grip's
anchor and the free hand's rest on the gun are now latched one per hand.

**The empty Tommy Gun's grip.** Waiting at the pouch, the reload clip holds its free hand down there, and the
two-handed grip's target followed it: every squeeze measured 1.4-1.5 grab radii off and went to the game (a
plasmid). The anchor latched at rest on the gun, the shotgun's since the morning, is now every gun's.

**The 20:54 run.** No drum would seat: the seat (where the drum sits, the latch's target) was read only while an
ejected drum falls, and a reload begun at the pouch with no drum in the gun never drops one - with no seat, only
the clip's own insert path start under the gun took a drum. The Tommy Gun's seat does not move with the clip, so it
is read at rest with the drum in (TG_AmmoClip's pose, every 0.5 s idle) and used by every reload of that gun.
The empty gun in the left hand measured 1.48 grab radii off: the per-hand grip anchor had no left-hand latch until
an idle in that hand. A hand with none takes the other hand's, reflected in the grip's frame about the gun's
centre plane along its sideways axis (`g_mirU`, `g_mirPlane` - the same flip `m4_pose` gives the grip bone).
The shotgun's gun-in-hand rest is now kept per gun across a weapon switch (four guns), and a new one is taken
only from an idle settled for 0.5 s, not the empty gun's: after a plasmid mid-reload, the first idle frame of the
re-equip was taken as the rest and held through the next reload.


## 2026-10-21 - The sound table: an action, a part of the game's own sound

Step 6 (HELD_GUN_AUDIT.md 2.6). `gun_sounds.h` (pure, 26 host checks) is the one place that says which
action plays which part: the Tommy Gun's drum out / drum in / bolt back as parts of its reload sound, the
shotgun's pump back / pump forward as parts of its reload-end sound (PumpShotgun whole when the part cannot
be cut), and the dry fire as the game's DryFiring on the weapon with the ammunition's tag - the `pcm`
timeline numbers unchanged. The actions come from the reload machine's phase transitions BY KIND (the
phase that ended: a first pull or the eject is the magazine out, an insert seated the magazine in, a slide
racked the bolt back - `reload_actions`) and from the pump's strokes (`pump_actions`), so the pistol's
reload raises the same actions and is silent only because the table has no rows for it yet (a run with
the pistol reloading would list its events). `manual_reload::play_action` is the one caller of the sound
engine; `tommy_sound`, `stroke_sound`'s phase numbers and the dry fire's own call are gone. No behaviour
change intended.

## 2026-12-30 - Which Windows output the game plays on

The game has two sounds to place, and both start on Windows' default output:

- FMOD Ex 4.44.53 plays the game's sound. The init function (RVA 0x7B9D10) reads the current driver and its guid,
  then calls `System::init`; the output it gets is WASAPI. `System::setDriver` on a running system moves it to
  another output in about 30 ms, also when the two outputs differ in sample rate or the system was set to 7.1.
- Bink plays the films' sound through a DirectSound device that the game opens itself with `DirectSoundCreate8`
  and no device guid (RVA 0x616BD0), once, 1 to 2 s before the first Present.

FMOD's driver guids and DirectSound's device guids are both the guid part of the Windows endpoint id.
RVA 0x7B9820 is the game's FMOD device-list callback: when an output goes away it selects driver 0, otherwise it
looks its first output up by guid and selects that again. `audio_output.cpp` therefore replaces the argument of every
`setDriver` and does not only call it once.

The headset's output comes from the runtime (`core/vr/headset_audio.cpp`). VDXR and Meta have
`XR_OCULUS_audio_device_guid`. SteamVR 2.19.7 does not offer it; there it is OpenVR's
`Prop_Audio_DefaultPlaybackDeviceId_String` on the HMD, or the output picked by hand in SteamVR's audio settings.
On the Steam Frame that is "Steam Streaming Speakers". The OpenVR connection is closed before the OpenXR instance is
made, because both live in the same vrclient.dll.

Found with the import table and the decompiled callers; the driver change and the guids were measured with a small
program that opens fmodex.dll and DirectSound without playing anything.
