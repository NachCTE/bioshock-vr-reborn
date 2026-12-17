# 2026-12-16 - BS1: the research camera drawn by the mod, not spawned

The camera in the hand was a spawned `PhysicalReactiveActor` with the pickup's mesh. It collided with the player, the
fingers went through it, and the engine has the mesh only in four maps. Now the mod reads the mesh and its texture out
of the installed game's files at start (`camera_model.cpp`) and draws them itself right after each draw of the hands,
reusing the hands' own constants (`camera_render.cpp`). It needs no actor, so nothing collides. It works in every
map, sorts against the fingers by the hands' depth, and follows the drawn hand through mirroring and hand-overs.
Rejected: lifting the seek-free gate to load the package (the loader faults); a Blender-made asset shipped with the
mod (it would be game-derived content in the repo or the release); a hardlinked package copy (the engine refuses it).
Nothing from the game's files is written to disk or shipped: the read is in memory, at run time, from the user's own
install.

- **2026-12-16 - BS1: the research camera's screen drawn on the camera, from the eye's own scene.** The XR quad
screen sat on the controller and drew over the hand and the camera. The screen is now a quad on the drawn camera in
the hands' pass, depth-tested like them, and its picture re-projects the eye's scene (copied just before the hands)
along the lens rays. Rejected: a second scene render from the lens (a full extra pass per eye); the core's crop of the
final eye image (wrong tone map, and it already holds the hands, which would show on the screen).

- **2026-12-16 - BS1: the game's foreground over world screens with a second projection layer.** A screen in the
world is an XR quad, composited over the whole eye image, hands included. The eye images now carry the foreground
mask in alpha, and the same images go in again as a second, alpha-blended projection layer after the quad. Chosen
over drawing the menu into the scene (it would take the game's tone map, blur and pause tint) and over a depth-tested
layer extension (not on VDXR). Rejected for now: keying the menu out of the first layer and putting the quad under it
(needs each eye's view of the quad's own alpha).
