# 2026-12-15: the BS1 research camera judges photos from the hand, and shows them on a cropped screen

The photo's view is changed inside `CalculatePhoto` only: its body takes the view from `eventPlayerCalcView` and the
FOV from the controller, so a flag in the camera detour and a FOV swapped for the call make the game judge the
subject in a cone in front of the hand. The rest of the frame keeps the head's view. The screen is a crop of the left
eye's image, not a second render: BS1 has no render-to-texture the mod can call, and a second scene render would cost
a whole eye. Rejected: a laser like the other weapons (the photo is graded on centring and size, which a ray cannot
show); keeping the HUD lens (a flat sheet over the whole view in VR).
