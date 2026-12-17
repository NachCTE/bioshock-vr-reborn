# 2026-10-10: DLSS/DLAA and the alternate frame warp - transport in core, policy in the adapter

The Dishonored VR mod's process, ported to BS1 (`bioshock1/TEMPORAL.md`). The split follows
the decoupling rule: what is genuinely game-agnostic AND new went to core, every default off -

- `core/gfx/dlss_client` + `dlss_ipc.h` and `src/tools/dlss_host`: the 32-to-64 NGX
  transport. NGX is x64-only and all three games are x86, so any of them would need exactly
  this; it does nothing until an adapter starts it.
- Four seams, each null by default so BS2 and Infinite run the old path byte for byte:
  `frame_inspector::set_draw_tap` (the game's depth binding), `vr::set_eye_processor`
  (replaces the backbuffer copy for stereo eye images), `vr::set_eye_output_size` (larger
  eye swapchains for super resolution), and the AlternateEye pair `set_aer_eye_source` /
  `set_held_rebuild` (an adapter-named eye per image, and a held-eye rebuild every present).
  `blit::stretch_copy` backs the output size. Rows in `PORT-CANDIDATES.md`.

Everything that knows BioShock - which depth surface is the world, the cameras, the hands
pass, when history is valid, the F10 controls - is in `bioshock1r/temporal*.cpp` and
`afw_gpu.cpp`. Two choices worth recording: the guides use the GAME'S camera from CalcView
(not the XR pose model), so walking and stick turning are exact; and the Dishonored body band
is off for BS1, because BS1's world depth does not contain the arms - they come from the
foreground pass, which becomes DLSS's bias mask and the warp's hand depth instead.
