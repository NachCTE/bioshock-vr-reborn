# 2026-07-31 (session 34) - who owns the frame loop, and whose code a core fix may move

- **THE PER-GAME MODS STAY DECOUPLED; duplicate code is the cheap option (user directive).**
  Copying a BS1 behaviour into `bioshock2r/` beats promoting it to `core/` or parameterising the
  BS1 version. BS1 is the headset-accepted baseline, and a BS1 regression costs headset time even
  to *detect* - so an abstraction extracted mid-flight turns every BS2 change into a possible BS1
  regression. Consolidation is a dedicated session in the polish milestone. The same was said for
  the BioShock Infinite mod. **Corollary, and it shaped this session's fix: when a change to
  `src/core/` is unavoidable, it must be purely ADDITIVE - new state defaulted to today's
  behaviour, switched on by the adapter that wants it.** Detached pacing is core code that only
  BS2 turns on; BS1's path is byte-identical until BS1 opts in on its own test.
- **A DIAGNOSIS THAT THE TELEMETRY REFUSES IS NOT A DIAGNOSIS.** Session 33 concluded the frame
  handoff paced the game and wrote it into three documents. The evidence quoted in the same
  breath - `lastWait 0 ms`, `timeouts 0` - says the wait returned instantly and the handoff never
  reached its deadline, so neither call could have cost the measured 100 ms. The failure was not
  the guess; it was promoting a guess to a finding while the contradicting numbers sat in the same
  log line. **Before fixing a stall, time every phase of the path it is on**, and prefer a fix
  whose correctness does not depend on which phase turns out to be guilty.
- **An unfocused session must not own the game thread's frame loop.** The two duties are separable
  and belong on different threads: SUBMISSION (keep a live frame loop so the runtime can re-grant
  FOCUSED - session 28's requirement, preserved) and PACING (the game thread must never block on a
  runtime whose cadence is not the display's). Splitting them is what makes "keep submitting, stop
  waiting" implementable without choosing between a freeze and a permanent unfocus.
- **BS2 fills the headset eye by FOV, never by aspect - the exact opposite of BS1's policy.** BS2's
  law fixes `tanV` against a 16:9 reference regardless of backbuffer aspect, so a squarer
  backbuffer only narrows the horizontal and buys no vertical view at all; the FOV option is the
  only lever. BS1's square-backbuffer policy exists because its law is a true horizontal, where
  aspect *is* the lever and no FOV write is needed. Fourth never-copy instance after the ini keys,
  the cb0 offset and the FOV law - and the first where what would have been copied is a *policy*
  rather than a number or a formula.
- **The default-OFF rule for render levers is overridable, by the user, on the record.** `vrfov`
  ships DEFAULT ON on BS2 because the user asked for the outcome it produces ("I want the visual
  space to be the whole screen/FOV") after the defect was measured. The rule exists so an unjudged
  lever cannot silently change a headset-accepted configuration; it does not exist to overrule the
  person doing the judging. Flipping a default needs a measurement and an instruction, and this
  had both.
- **Ship the number that justifies the toggle NEXT TO the toggle.** The FILL THE VIEW control shows
  rendered fov, eye fov and the missing degrees. In-headset the user cannot read a log, so a
  control without its measurement is a control they can only judge by vibe - and "black bars"
  versus "38% of the eye's height is unfilled" are very different bug reports.
- **(2026-08-02, session 36) The fix for a race is removing the wait, not narrowing it - and the
  proof is a counter, not a soak duration.** BS2's stereo freeze was Draw's tail flush handshake
  doubled by the second draw; `wait2/s` (latch state sampled at second-flush entry) showed the
  INFINITE wait was entered on EVERY doubled frame at every resolution, so no timing knob could
  ever have made it safe. `reentry 1t` (BS1's flush-point hook, duplicated into bioshock2r with
  fresh constants per the decoupling rule) makes the wait structurally unreachable: `wait2/s == 0`
  by construction, measured. A backend selector (AlternateEye default) shipped mid-session as a
  floor and was flipped back to full-rate SR-on-1t the same day, on a green 10-minute soak - the
  selector survives only as `vraer` plus the `srdev` repro gate.
- **(2026-08-02, session 36) A watchdog episode the game recovers from is a load, not a wedge -
  permanence is the verdict, the watchdog is the cry.** Save loads and respawns legitimately stop
  presents >4 s, and the widened stall watchdog fires on them; the soak now gives every episode a
  30 s recovery watch (log growing = load, counted and reported; silence = the freeze, fail). The
  alternative - teaching core to distinguish loads - would have traded diagnostic stacks for
  silence exactly where stacks are cheapest. Lesson bought by -KillOnFail killing a healthy game
  the moment the user finished loading their save into it.
- **(2026-08-02, session 36) The simulator force-grants focus, so every session-state negotiation
  bug is INVISIBLE to it - VDXR state handling is only ever proven on the real runtime.** The first
  real headset attach since the detach lever landed found two in one evening: bring-up (a
  never-focused session must pump frames to REACH focused) and re-attach (VDXR never re-promotes a
  session submitting empty keepalives - it parks at VISIBLE/shouldRender=0 forever). Both were
  structurally unreachable in the sim and in flat soaks (no runtime = no session). Consequence for
  verification: state-machine changes get a headset smoke test at first opportunity, and "black
  void + VD environment" is read as BACKGROUNDED (foreground the app in the headset), not broken.
