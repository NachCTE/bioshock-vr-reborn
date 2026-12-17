# 2026-10-10 (second round): stereo methods as one BS1 choice; the eye is a property of the FRAME

The first headset run of the alternate frame warp flickered between the eyes: the eye was
flipped per CalcView CALL, and BS1 makes about four calls per frame (`bioshock1/TEMPORAL.md`).
The rule now: the eye belongs to the frame, decided once at the render view (the CalcView
inside the gameplay scene build) and carried by every call of that frame - what BRVR's leader
site and Dishonored's per-draw tag both do.

AER (BRVR's method) and AFW (Dishonored's) became one F10 choice, "Stereo method", owned by
`bioshock1r/alt_eye.cpp`; SequentialReentry stays the default. AER reuses core's existing
SequentialReentry pair path instead of a new submit mode: a pair of alternate-eye frames,
tagged L then R through `vr::sr_push_eye`, IS what that path already pairs into one XR frame
with one locate's pose - so the BRVR behaviour needed no new compositor code. What makes the
two frames one instant lives in the adapter: the right frame takes the left frame's head
sample and per-call-site cameras, and the engine's frame delta is held on the right frame
(BRVR's DeltaClamp; re-derived in `patterns.h`). The one core addition is opt-in and off by
default: `vr::set_sr_drift_resync`, BRVR's eye-queue drift resync, which only BS1's AER
switches on (a row in `PORT-CANDIDATES.md`).
