# 2026-07-25 - Synthetic gamepad: last-hop IAT injection + driving the engine's own pad path

**2026-07-25 - Synthetic gamepad: last-hop IAT injection + driving the engine's own pad
path.** The proxy post-hook seam alone was insufficient twice over: the Steam overlay
code-hooks the export thunk of every loaded xinput DLL (calls die inside Steam Input before
the proxy body runs), and the remaster never calls UWindowsViewport::UpdateInput - the only
pad-read in the image - in windowed mode (boot-time GetState probe only, no re-probe ever).
Shipped shape: (1) core/input/xinput_bridge composes synthetic state (XR slot + self-expiring
seam test slots, buttons OR / triggers max / larger-magnitude axes, bridge-owned packet
counter) and re-points the game's IAT ord-2 slot at its wrapper, keeping the previous target
as passthrough so Steam-served real pads keep working; (2) game/bioshock1r/input_drive arms
the engine's own UWindowsClient::SetUseController(TRUE) (UI prompts + game-level gates flip
properly) and calls viewport->UpdateInput(0, dt) once per present from the CalcView detour,
SEH-guarded, so the STOCK pad pipeline consumes the composed state; (3) core/vr/openxr_input
is a sibling .cpp fed handles at five runtime lifecycle points (no globals exposed, runtime
file stays display-only). vrinput enable persists via a marker file read at DLL attach
because the client-init probe runs before the command seam's first poll. Rejected: always-on
connected reporting (violates passthrough-when-off), WM_DEVICECHANGE nudging and the
UseJoystick/UseController ini keys (all provably ignored), MinHooking UpdateInput (nothing
calls it - there is nothing to hook), and dpad chords on Touch (hidden state; the M8 radial
wheels own discrete selection).
