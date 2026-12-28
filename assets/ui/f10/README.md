# F10 Rapture artwork

These six original PNGs were created for this menu during the 2026-10-08 design
work. They are not extracted game assets. They are the byte-identical assets
used in the approved native ImGui draft: underwater background, brass section
banner, bronze button, selected gold button, glass pipe and water fill.

`menu_resources.rc.in` embeds them in the DLL and in the offscreen preview.
The BS1 menu loads the BC7 `.dds` copies (321-326) straight into GPU memory. When
one is missing or cannot be used, Windows Imaging Component decodes its PNG
(301-306) instead; the BS2 menu always uses the PNGs.
The renderer uses alpha bounds and three-slice caps without modifying the PNGs.

After changing a PNG, make its `.dds` again: crop to the pixels with alpha above 8,
bring each side to a multiple of four (grow into the transparent padding, trim art
that has none), and save as `BC7_UNORM` with a DX10 header and one mip level.

No artwork has to be installed separately. Fonts are loaded from Windows, with
an ImGui fallback; font files are not redistributed.
