## Notes

Thanks to [J_W_I_](https://github.com/j-w-i/OpenSK-Vita) for creating OpenSK-Vita, an open-source reimplementation of Skyrim's engine that plays the whole 2011 game from data converted from your own copy.

OpenSK contains no game data. Before the first launch, convert your own copy of Skyrim (2011) on a PC with the OpenSK converters (see the Compile section of the upstream repository, or `scripts/convert_all.py` in this repository) and copy the converted files, including `opensk_manifest.txt`, into `opensk/gamedata/` on the device (about 6.5 GB). Skyrim Special Edition data does not work, and converted files must never be shared.

Settings live in `opensk/conf/opensk.cfg`: render resolution (640x480 by default), aspect (`auto`, `4:3`, `16:9`, `stretch` or a fixed ratio), FPS target, draw distance, shadows, stick deadzone, FOV and quality profile. The HUD follows the chosen aspect automatically (4:3 and 16:9 layouts). Controls can be remapped in the pause menu (Journal, System, Controls); hold Select + Start for the PortMaster exit.

## Controls

| Button | Action |
|--|--|
| Left stick / Right stick | Move / Look |
| A (Cross) | Use: talk, open, take |
| B (Circle, held) | Sprint |
| X (Square) | Draw or sheath weapon (held: shout) |
| Y (Triangle) | Jump |
| L1 / R1 | Block or left hand / Attack or right hand |
| D-Pad Down | Sneak |
| D-Pad Left | First / third person |
| D-Pad Right | Shout |
| D-Pad Up | Favorites |
| Select | Skills, Magic, Items, Map (held: Inventory) |
| Start | Journal: quests, save, load, settings |

## Compile

Build natively on aarch64 in a PortMaster build environment (an Ubuntu 22.04-class chroot) with CMake, Ninja, Python 3, SDL2 and OpenGL ES 3 headers/libraries installed. The system SDL2 and GLES libraries are used at runtime; nothing of them is bundled.

```bash
git clone https://github.com/buffgwen/OpenSK-Portmaster.git
cd OpenSK-Portmaster
cmake --preset portmaster
cmake --build --preset portmaster
```

The finished binary is `build/portmaster/engine/app/osk`. Check its glibc floor before shipping (`objdump -T` for the highest `GLIBC_2.x` symbol) and set `min_glibc` in `port.json` accordingly.
