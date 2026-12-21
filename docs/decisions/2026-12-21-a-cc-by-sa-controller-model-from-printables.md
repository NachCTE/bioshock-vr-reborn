# 2026-12-21 - the fallback controller is a CC BY-SA model from Printables, shipped beside the DLL

This refines 2026-12-21-our-own-controller-model-when-the-runtime-has-none.md, which built the fallback controller in code.
The owner found the procedural shape too rough and supplied a community model of the right Quest 3 controller from Printables (author paul delta), licensed CC BY-SA 4.0.

`tools/blender/controller-from-stl.py` scales it to metres, decimates it to about 3000 triangles, turns it into the grip pose frame, mirrors it for the left hand and adds empty anchor nodes for the F10 preview's label lines.
The two `.glb` files and their attribution live in `assets/models/controllers/` and are installed and packaged as separate files beside the DLL.
They are not embedded, so the share-alike terms cover the model files and not the mod's code.
The procedural model stays as the fallback when the files are missing.

Rejected: embedding the model in the DLL as a resource, which would mix CC BY-SA content into the binary.
The earlier rejection of Meta's own models still stands; this model is a community work under an open licence.
