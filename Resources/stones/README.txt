LOADOUT STONES
==============

One PNG per stone, named after it in lower case (ember.png, chrono.png, ...).
Loadout builds in every PNG in this folder and uses it in place of its own
procedural render. Delete a file and that stone falls back to the built-in one.

To replace a stone, keep:
- Square canvas, 512 x 512 px (bigger is fine; keep it square).
- Transparent background (PNG with alpha).
- The stone filling the circle edge to edge, centred: its diameter = the image width.
- Light coming from the upper left, so all stones match each other and the UI.
- The same file name.

Loadout adds its own soft halo, inner glimmer and twinkles on top, so leave
those out of the image (or turn them down) to avoid doubling up.
