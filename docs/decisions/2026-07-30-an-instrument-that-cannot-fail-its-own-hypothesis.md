# 2026-07-30 - an instrument that cannot fail its own hypothesis is not evidence

**2026-07-30 (session 28): an instrument that cannot fail its own hypothesis is not
evidence.** `fovaudit pose on` was built to check that the submitted layer pose matches
the pose the frame was rendered from, and it compares `projViews[0].pose.orientation`
against `g_consumedHeadQuat` - both stamped from the same `xrLocateViews` generation.
`delta 0.00 deg` through real head sweeps was therefore guaranteed by construction, and
it was written up as having eliminated the pose hypothesis. Rule: before trusting a null
result, name the two sources and check they are independent. Where the render-side truth
already exists (here: `g_eyeCamRot[eye]`, the rotator the drive actually wrote, stashed
per eye per tick), the audit must compare against THAT.
