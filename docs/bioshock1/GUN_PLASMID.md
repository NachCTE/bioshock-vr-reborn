# BS1: a gun and a plasmid at once

Branch `feat/bs1-gun-plasmid` (from `main` at 33550da, 2026-12-11). F10 > Controls > Gun + plasmid, off by
default. Status: simulator-checked plus five headset runs; merged to `main` on 2026-12-11 (the user: works well
enough, the open items below are fixed later).

## What the player gets

- With a weapon in hand, the gun stays in the RIGHT hand and the player's last plasmid sits in the LEFT hand.
- LT casts the plasmid from the left palm. RT fires the gun. The game never swaps hands modes.
- The left hand wears the plasmid's look (fire, ice, electricity) and plays its idle and cast animation.
- The left hand becomes the game's normal hand while it works the gun: holding the fore-grip (two-handed), or any
  part of a manual reload.
- The plasmid wheel or dial picks the left hand's plasmid without putting the gun away. A short squeeze of the left
  grip no longer swaps to plasmids. The wheel stays shut while the gun is held two-handed or a manual reload runs.
- Each hand has its own laser and reticle. F10 > Aim sets a colour per hand (reticle and laser) and a reticle size
  per hand. Defaults: the right hand as before (white reticle, red laser), the left light blue.

## How it works

The BS1 engine holds ONE hands mode at a time: a gun in the right hand, or a plasmid in the left. Pressing LT with a
gun out runs `SwitchAndFireAbility` and then `SwitchHandModes`, which puts the gun away. The feature works around
this rather than patching the engine.

1. **The plasmid runs on a second hands actor.** Staging's `second_hands.cpp` was built for dual plasmids, with the
   second actor on the right hand. It now takes the physical hand it serves (`tick(mainHands, wanted, hand)`;
   `hand()`), and a change of hand makes a new pair. With a gun out it serves hand 0 and holds the pawn's
   `LastAbility`: Telekinesis on the player's own object, any other plasmid on an object of its own.
2. **Trigger routing.** `hand_loadout.h` `resolve(..., gunPlasmid)` gives hand 0 a plasmid with `ownHands`. The
   router sends LT only to the second hands (`own[0]` -> `second_hands::set_trigger`) and RT to the game's weapon
   trigger. Host tests are in `tools/tests/hand-loadout-tests.cpp`.
   While the hand without the gun works it (held two-handed, or a manual reload) that hand's trigger does nothing until
   it is let go and pulled again, with the gun in either hand (`dual_cast_pad_impl`).
3. **Aim.** A cast from the second hands takes the hand they serve (`aim.cpp` AbilityFireDetour and
   AbilityInitDetour; Telekinesis `TkRayDetour`). With a gun out, the left ray leaves the palm: the grip pose's +X
   points out of the left palm (`hand_grip.h`), 4 cm out, turned by the F10 "Palm aim tilt" calibration knob.
4. **Placement.** `bones.cpp` `rig2_place` writes the second hands' `PlayerViewOffset` so their left palm sits on
   the drawn left palm, and aims their cast socket along the left ray. In Weapon mode the game's FireballSocket is
   already aliased to the wrist, so the socket is found by name.
5. **Drawing.** `palette.cpp` draws the second hands' own LEFT arm, placed as the game's left hand
   (`finish_hand(p, 0)`, then mapped into their actor space). The game's mesh folds its left arm away.
   `set_second_draws_left(on)` is set every frame; off takes effect at once, so the swap has no gap.
   While the second hands are in `HandsOffscreen` (no plasmid owned yet), the game's own left arm is drawn: that
   state's pose is a put-away one, and an arm solved from it tears.
6. **The pose the drive composes.** `m4_pose` returns the second hands' left-arm bones (their last sound
   evaluation of the same skeleton, however old: an open wheel pauses them). The drive's corrections are then made
   for the arm that is drawn. The free-hand pose engine (hand_pose) is skipped for that hand, because it rebuilt the
   hand from the gun pose with relaxed fingers.
7. **The wheel.** `swap_hold.cpp`: with a gun out, the wheel's held `SwitchHandModes` is dropped, any
   `SwitchHandModes` outside an open wheel is dropped, and the last `SelectPlasmid "class=<name>"` becomes the pawn's
   `LastAbility` (`second_hands::pick_left_plasmid`).
8. **The bumper tap.** The game answers a bumper tap (about 125-156 ms) natively by switching to plasmids, with no
   fscommand to hold. `dial_input.cpp` holds a shorter left-bumper press to the game for 400 ms
   (`kMinLbHoldMs`, a guess; the real window is between 156 and 406 ms). The wheel then opens and closes on no pick,
   and its swap is dropped.
9. **The gun coming off.** Measured in the simulator: a plasmid change on the second hands unequips the player's
   gun inside the game. Its `Base` is cleared and `bHidden` is set, while the game's hands stay in a weapon state.
   This happens on an equip and even on a fresh pair. The script corpus explains it: the hands' animation notifies
   (for example `AnimNotify_SetHandsVisible`) act on the LOCAL PLAYER's hands
   (`Level.GetLocalPlayerController().Pawn`), not on the actor playing the animation. The first fix hung the gun back
   with `AttachToBone`; in the headset that drew it under the hand, left a ghost copy after a weapon change, and the
   gun stopped firing. The game is now asked to equip the gun again with `ShockPawn.Equip(gun, forceSwitch)`, once
   per loss. In the simulator the shotgun re-equipped with its animation and fired afterwards.
10. **XR fallback colours.** Without DLSS or frame warp the aim is drawn as XR quads. The core runtime
    (`openxr_runtime.cpp`) now uses a five-tile colour atlas, one tile per consumer: slot 0 and 1 laser, slot 0 and
    1 aim dot, and the default red. Colours come from `LaserConfig::rgb` and `AimDotConfig::rgb`. Laser slot 1 now
    keeps its fixed ray; it used to re-derive the beam from the controller with the other hand's trims.
11. **The gun in the left hand (2026-12-15).** A gun handed to the left hand mirrors the hands, and the plasmid
    goes to the right hand: the second hands serve hand 1 with `second_hands::gun()` set, and their casts take the
    plasmid aim role 0 (`second_hands::role()`), which the input puts on the right controller with the gun on the
    left. `m4_pose` mirrors their left arm onto the right in place of the game's free left arm, `palette.cpp` draws
    it there (`set_second_gun_right`, as for dual plasmids), and the palm ray leaves the right palm along the grip's
    -X (`hand_grip.h` `palm_ray`). The trigger router stays on for it: its loadout is by role.
12. **A new plasmid puts the gun away (2026-12-29, #363).** `ShockPlayer.AddAvailableAbilityClass` makes the new plasmid the active one, so the game's hands leave the gun and idle in plasmid mode.
    `second_hands::keep_gun` then calls `ShockPlayer.SwitchToWeapons`; the new plasmid stays in the other hand.
    A save made in plasmid mode shows no gun first, so nothing is asked (`hand_loadout.h` `GunKeep`).
    Simulator: `vrcheat plasmids` reproduces it, and the gun is back 0.3 s later.

## Open

- **EVE refill with a gun out: done (2026-12-11; simulator, then accepted by the user in the headset).** A left-trigger pull that starts no cast (no
  EVE for it) asks for an EVE hypo. The steps:
  1. `CurrentHypo` is cleared.
  2. `ShockPlayer.UseHypoByClassName('BioAmmoHypo')` is called. Through the item's use it sets `CurrentHypo`, but
     only when the game accepts: a hypo is owned and the bar is not full.
  3. The second hands get `UseBioAmmoHypo()`. Their `InjectingEve` state plays `Eve_ArmJab` on the plasmid hand,
     and its end runs `OnCompletedInjectingEve` -> `CurrentHypo.FinishedUsing`.

  The simulator went from EVE 0 to 35. The jab drops the gun as plasmid changes do, and point 9 re-equips it.

  The reload button held for 0.5 s asks for the same steps, with EVE left in the bar too (`hypo_hold.h` `HypoHold`,
  simulator, 2026-12-30). The game reloads on the press, so the press is kept back only while a hypo could be used.
  Without gun + plasmid the game's own hands inject (`HypoSwap`): `SwitchToPlasmids`, `UseHypoByClassName` once they
  idle, `SwitchToWeapons` once the injection is over.
- **Headset checks: done (2026-12-31; accepted by the owner, the wheel lock checked in the simulator):**
  - the cast animation on the plasmid hand;
  - the gun staying in the hand over several plasmid changes;
  - the palm aim and its tilt;
  - the per-hand colours, in both the in-image and the XR quad paths;
  - the wheel lock;
  - the arm swap at the fore-grip.
- **The plasmid quick switch: done (2026-12-14; accepted by the user in the headset).** With a gun out, a left-grip squeeze let
  go within 250 ms (`dial_input.cpp`, `kTapMs`) also calls `second_hands::cycle_left_plasmid`. That moves the left
  hand to the next slotted plasmid, taken from `ShockPlayer.AvailableAbilities` in slot order and written into
  `LastAbility`.
  - The bumper reaches the game at once, so the plasmid wheel opens on the press, as the weapon wheel does. The first
    build held it back 250 ms, and the user found the wheel slow. The 400 ms bumper hold of 2026-12-11 is gone.
  - A tap's wheel closes before the movie sends its `SelectPlasmid`, which would put the plasmid in the gun hand. With
    a gun out, `swap_hold.cpp` drops a `SelectPlasmid` sent outside an open wheel (simulator, 2026-12-14).
  - Rapid switches cut the gun's re-equip short, and the gun stayed gone (headset). A gun still off the hands
    `kReequipRetryMs` (700 ms) after it was asked back is asked again. It is also asked back when it was seen drawn on
    the game's hands and is now `bHidden` there while they idle. The headset run that accepted the fix logged only
    the came-off path, so the hidden path is unproven.
  - Not done while the hands are on the gun (a two-handed hold, or a manual reload under way), or with "Open with
    grip + trigger" on.
- **Diagnostics left in place:** `[gunplasmid] the gun ... hung back`, and the first 40 non-stick fscommands with a
  gun out (`[swaphold] gun + plasmid: the movie sent ...`).

## Simulator traps learned

- The game stops presenting while its window is in the background, which stalls the simulator. Send a `game-cmd`
  (it foregrounds the window) before each `xrsim-cmd`. A trigger pulse needs about 1.5 s between down and up.
- The boot save starts in plasmid mode, and the first RT pulse after boot is often eaten. Pulse twice.
- `vrcheat plasmids` equips a plasmid, which puts the gun away.
- DLSS and frame warp default to off, so the simulator and a default headset draw the aim as XR quads, not in the
  image.
