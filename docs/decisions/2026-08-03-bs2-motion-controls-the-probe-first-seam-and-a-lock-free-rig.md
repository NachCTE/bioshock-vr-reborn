# 2026-08-03 (session 39) - BS2 motion controls: the probe-first seam, and a lock-free rig

- **A GNames census settled the dispatch question instead of per-name guessing.** The
  fire-chain names' cached-index globals (Lane A) can only prove a name is REGISTERED, not
  that native code dispatches it; the census (every ProcessEvent dispatch's UFunction name
  index, deduped, printed via GNames) observes the whole dispatch surface at once. Two
  self-deriving steps keep it layout-assumption-free: the FName ctor falls out of the
  existing PlayerCalcView scan, and the UFunction name offset is found by scanning the
  LEARNED CalcView UFunction for its own known index (ambiguity is logged; garbage census
  text would name a wrong offset immediately). One boot, decisive verdict, and the
  instrument stays for every future by-name question on this game.
- **The seam hooks land on the C++ impls, telemetry-first.** Same verdict as BS1 but
  re-derived (0 PE hits over 6 live fires); the weapon impl was found by a vtable-slot
  census (classify every slot by `ret imm` + writes-through-pointer-args) rather than
  BS1's nativemap (which this build simply does not have), and the ability impl by a
  .text sweep keyed on the pawn loc/rot displacements the weapon impl proved. Hooks
  enable at boot but only COUNT until `vraim on` + a live ray source - the decal proof
  ran against the same build that ships.
- **bioshock2r composes hands at true geometry with NO render-lock domain** (per the
  session-39 brief and session 21's user-accepted verdict: the lock's own correction WAS
  the +-90 deg laser-vs-gun drift). The mechanism/policy split (bones.cpp/hands.cpp) is
  kept from BS1 so an actor-mode fallback stays one policy swap away, but the lock,
  lockgain, lockdgain and lockpull levers are deliberately not ported. Acceptance was
  measured, not assumed: aimRayMaxDevDeg constant across a five-station controller sweep
  on the first build.
- **The bone cluster is runtime-configurable (`vrbones cluster`), defaulting to the whole
  rig on the right controller.** The per-hand split needs the bone-name map; shipping a
  configurable cluster means session 40 derives indices by name and flips a default
  instead of rebuilding, and the flat instruments already measure the thing that matters
  (aim/model sync).
- **Session-39 code is a ZERO-core-diff feature.** Everything rides existing public core
  APIs (`get_hand_pose`, `set_laser`, `set_aim_dot`, xr_math, pattern_scan primitives) -
  the BS1-risk surface was never touched, which is what makes the deferred-BS1-regression
  policy safe for another session.
- **Session 40: the bone drive composes ON the authored pose, not over it.** The rigid map
  used to be `delta = qtc * conj(refQ_anchor)`, which makes the anchor's rotation become the
  controller's outright and throws the mesh's authored frame away. On BS2's rig that frame is
  ~81.6 deg off the view frame, and that discarded rotation WAS the "~90 deg constant offset"
  the first look reported. It is now `delta = qtc` - every cluster bone keeps its authored
  rotation and the whole cluster turns by the controller's rotation relative to the AHands
  actor (which carries the view rotation). A controller aiming where the view aims reproduces
  the engine's own pose exactly. This is equivalent to a per-cluster bake of `refQ_anchor`,
  but it is self-deriving: nothing to re-bank when a weapon, animation or rig changes, which
  is why it was preferred over the baked constant the session-40 plan called for.
- **Per-hand clusters are baked INDEX RANGES; the bone-name map is a diagnostic** (BS1's
  conclusion, re-reached on BS2). `vrbones names` exists to DERIVE the ranges once - it is
  never in the drive path. The anchor is the bone the attachment renders from (right = the
  weapon pivot 63, proven by driving it alone and watching the gun move), falling back to the
  wrist where nothing attaches (left = 7).
- **BS2 renders BOTH lasers and BOTH aim dots at once** (user decision, session 40): BS2 is
  natively dual-wield, so unlike BS1 there is no single "active hand". This is the session's
  only core change, and it is additive by construction - `set_laser_slot(1, ...)` /
  `set_aim_dot_slot(1, ...)` are new entry points that no BS1 path calls, slot 0 keeps the
  exact behavior `set_laser` always had, and the dot budget is SHARED (kMaxLaserDots across
  both beams) rather than doubled, so the compositor layer arrays do not grow. Worst case
  went from 11 layers to 12 of the 16 a runtime must accept; measured live at 11.
- **The input pump lives on the ProcessEvent lane, not CalcView** (BS1's site). BS2's menu
  never runs PlayerCalcView, and pad menu navigation is exactly where a pad drive has to work
  first. The lane already hosted the command poller for the same reason. It carries a
  re-entrancy latch because UpdateInput dispatches input events that re-enter the detour, and
  a nested command poll could flip `vrinput` or install hooks mid-pump.
