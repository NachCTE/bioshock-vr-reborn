# Laser as one beam (2026-12-15)

Kind: a core switch BS1 opts into; BS2 and Infinite keep the old default.

**Opt-in line:** `LaserConfig::beam = true`, with `farM` set to where the ray meets the world (BS1: `ULevel::SingleLineCheck` from the pawn, `hand_contact::ray_hit_uu`)

**Core default:** the dots from `nearM` to `farM`

**Why it might not transfer:** BS1 opts in through F10 Aim style "Laser beam". One quad turned about the ray to face the head; it is only as good as the hit distance the adapter gives it, so a game without a world trace keeps a beam of a set length. Simulator-checked on BS1, not headset-tested yet.
