# F10 Rapture artwork

These six pictures were created for this menu during the 2026-10-08 design work.
They are not extracted game assets: underwater background, brass section banner,
bronze button, selected gold button, glass pipe and water fill.

`menu_resources.rc.in` embeds them in the DLL, the launcher and the offscreen
preview. They are `BC7_UNORM` with a DX10 header and one mip level, cropped to the
visible art with each side a multiple of four. Both menus put them on the GPU as
they are and draw the frames with three-slice caps. The lossless PNGs they were
made from are in the git history of this folder.

No artwork has to be installed separately. Fonts are loaded from Windows, with
an ImGui fallback; font files are not redistributed.
