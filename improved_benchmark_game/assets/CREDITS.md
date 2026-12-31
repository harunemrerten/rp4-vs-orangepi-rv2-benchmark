# Sources of the graphics and sounds

| File | Source | License |
|---|---|---|
| `sprites.png`, `maps/` | Kenney, *Tiny Dungeon* and *Roguelike/RPG Pack* (www.kenney.nl), scaled and combined into maps | CC0 |
| `ui/*.png` (panels, buttons) | Kenney, *UI Pack - Adventure* | CC0 |
| `ui/font*.png` | DejaVu Sans Bold, converted to images | Bitstream Vera / DejaVu license (free) |
| `sfx/vurus.wav`, `sfx/patla.wav`, `sfx/hasar.wav` | Kenney, *Impact Sounds*, converted | CC0 |
| `sfx/balcik.wav` | Kenney, *RPG Audio*, converted | CC0 |
| `fx.png`, `music/`, all other files in `sfx/` | Generated with code for this project (`tools/assetleri_uret.py`, `tools/muzik_uret.py`) | Part of this project |

To generate them again, run `python3 tools/assetleri_uret.py <folder with the Kenney packs>` and `python3 tools/muzik_uret.py <the same folder>`. The first script needs Pillow. The second needs NumPy, SciPy and ffmpeg.
