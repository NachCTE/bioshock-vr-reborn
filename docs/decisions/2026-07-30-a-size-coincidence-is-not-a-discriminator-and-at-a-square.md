# 2026-07-30 - a size coincidence is not a discriminator, and at a square render target the post-FX rule stopped being one

**2026-07-30 (session 30): a size coincidence is not a discriminator, and at a square render
target the post-FX rule stopped being one.** Session 22 routed a post-tonemap draw in-frame
when `srv0 dims == target dims`, on the stated premise that post effects sample a
BACKBUFFER-SIZED texture while gameswf samples 2048x2048 UI atlases. The user runs 2048x2048,
where the backbuffer IS 2048x2048 and the premise inverts: measured, `postFxRejected=1604161`
against `postFx=2` genuine, i.e. about 30 gameswf HUD draws per interval taking the in-frame
exit. The rule is now structural - a post-FX source is something the engine RENDERED
(`BIND_RENDER_TARGET`), a UI atlas never is - which is stronger at every resolution rather
than only at square ones, and `vrcine postfx size|rt` keeps the old rule for a one-command
A/B. The general form worth carrying: a discriminator built from a numeric coincidence
between two quantities silently dies the day the two quantities coincide for another reason,
and it dies without an error. Prefer a property that is true BY CONSTRUCTION of the thing
being discriminated.
