# 2026-12-14: the controllers in the menus come from the runtime, in quads of their own

While a menu is up, `controller_models.cpp` draws the held controllers from `XR_EXT_interaction_render_model`: the
runtime knows the device, and the repository ships no assets. Each goes into a quad per eye
(`eyeVisibility`) through the controller's middle, drawn from that eye, so it has its own sharp picture and real depth,
and the game's frame, the temporal pipeline and the menu's quad are untouched. A projection layer does not work here:
SteamVR shows quad layers as overlays, over every projection layer, and the menu covered the controllers.
A runtime without the extension shows the beam alone. The glTF reader is our own (`glb.cpp`): the loader's jsoncpp is
built without exceptions and aborts the process on a file it does not expect. Rejected: drawing into the eye images
(the models would pass through frame generation and sit under the menu).
