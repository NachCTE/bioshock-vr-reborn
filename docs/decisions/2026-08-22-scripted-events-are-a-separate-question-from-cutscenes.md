# 2026-08-22 (session 64) - scripted events are a separate question from cutscenes

The session was queued as "port BRVR's scripted-event detector, then the rotation
toggles". Researching parity first turned up a finding that reframed it, and it
is worth keeping because the same mistake is available to anyone reading BRVR's
graveyard.

**BRVR's *cutscene* detector was not the thing to port; ours is already the
stronger one.** BRVR's `docs/CONSOLIDATION.md` - written 2026-08-15 explicitly
for the merge into this repo, comparing its `9e56d58` against our `5bc5999` -
records that it spent three sessions and nine graveyard entries hunting a
cutscene signal while having one the whole time: `DrawHook_CutsceneBarsActive()`,
fed by the textureless 29-vertex letterbox-bar draw, **exported with zero callers
anywhere in its tree.** That same draw is `bvr::hud::bar_draw_active()` here, it
is consumed, and `wantCine` combines it with four more signals BRVR has none of:
the backbuffer letterbox pixel watch, the view-actor vtable test
(`body::is_gameplay_view`), CalcView staleness, and the rendered-vs-claimed FOV
mismatch, all under hysteresis. Its own verdict: *"the cutscene work is not a
port. It is wiring on this side, plus four hardening signals from his side."*

**So `wantCine` was not touched.** What was genuinely missing here is a different
question: a scripted SEQUENCE, where the world renders, the HUD may be up, and
the game is moving the player through an authored moment. That is BRVR's M7
window, CONSOLIDATION's Tier 2 item 6, and it ports cleanly because it is
engine-side and offset-driven rather than render-side.

**Held in the producer, not the consumer.** `scripted_window()` is the union of
the animation and forced-move signals held open for a settable delay, and the
hold lives with the signals rather than in whoever reads them. BRVR learned that
from the Little Sister crawl: the two signals failed to overlap for a single
frame at 231 CalcView/s, its camera hook released and re-armed the aim inside a
live scene, and the field ran 18.6 deg off for the next 58 seconds. Two correct
signals that failed to overlap, not a racy one. Consumers layer their own
policies on top; none of them get to decide when a scene is over.

**Zero core change.** The signals, the policy and the F10 section all live in
`src/game/bioshock1r/scripted.cpp`, and `git diff s63-bs1-comfort -- src/core/`
is empty. The panel section registers through the adapter's existing
`drawDebugUi()` chain, which is where every other BS1 section already lives.
