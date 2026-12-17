# 2026-10-10 (third round): the frame inspector acts on the game's contexts only

The frame inspector hooks the immediate context's VTABLE slots, and a vtable is shared by
every `ID3D11DeviceContext` of that implementation in the process - including the OpenXR
runtime's own device's contexts, which it drives from its own threads. Seven driver crashes
under BS1's alternate frame warp (`nvwgf2um.dll+0x48153A`, a null object read on a driver
worker) ended with a dump that put our Unmap detour on Virtual Desktop's compositor thread:
the HUD and GFx classifiers, the AFW depth tap and the recorder had been running on the
runtime's contexts with our device's resources and unsynchronized state. `install` now takes
the game's immediate context, and every detour passes a context of another device straight
to the original (the immediate context by pointer; any other context classified once by
`GetDevice` and remembered). The game's own deferred contexts still count as the game's.
Behaviour for BS2 and Infinite changes only in that the runtime's contexts no longer reach
the classifiers - which they never should have. Details: `bioshock1/TEMPORAL.md`, "The sixth
headset run".
