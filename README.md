# RISC-V vs ARM: Graphics and User Experience on Embedded Linux

This repository contains the test game, the measurements and the survey answers of a study that compares two single-board computers:

- **Orange Pi RV2** (RISC-V, SpacemiT K1)
- **Raspberry Pi 4 Model B** (ARM, Broadcom BCM2711)

Both boards run a minimal Linux system without a desktop and play the same game under the same conditions. The game measures the system (Quality of Service, QoS), and 24 participants compared the two boards in a survey (Quality of Experience, QoE).

*Harun Emre Erten, Department of Computer Engineering, TED University. CMPE490 research project.*

## How the project was made

1. **First attempt for the Orange Pi RV2.** I first tried to build a complete RV2 image with Buildroot alone, including the kernel and the boot files. This attempt was not successful, and its image was never used in the project.
2. **Orange Pi RV2 image.** I then built an Ubuntu Noble image with Orange Pi's official build system, [orangepi-build](https://github.com/orangepi-xunlong/orangepi-build). I combined its kernel (Linux 6.6.63) and boot files with a minimal root file system built with Buildroot. This is the RV2 image used in the study.
3. **Raspberry Pi 4 image.** I built the matching Raspberry Pi 4 image with the same Buildroot version (2026.08.1).
4. **First test game.** Gemini and I wrote the first version of the game to try out the tests. It is in [`benchmark_game/`](benchmark_game).
5. **Improved game and final images.** Claude (Anthropic) rewrote the game to make it clearer, easier to use and easier to run, and adapted both images to it: automatic start, display and sound settings, and equal CPU conditions. The new game is in [`improved_benchmark_game/`](improved_benchmark_game).
6. **Study.** 24 participants played the improved game on both boards and answered the survey. The data is in [`results/`](results).

## What is where

| Path | Contents |
|---|---|
| `improved_benchmark_game/` | The game used in the study |
| `improved_benchmark_game/src/` | C++ source code |
| `improved_benchmark_game/config/` | Test length and load settings, identical on both boards |
| `improved_benchmark_game/board/` | Start-up script and Raspberry Pi boot settings |
| `improved_benchmark_game/tools/` | Scripts to cross-compile, install into an image and compare results |
| `improved_benchmark_game/README.md` | Detailed manual of the game |
| `benchmark_game/` | The first test game, kept for reference |
| `results/orpi_results/` | Orange Pi RV2 measurements, one folder per participant |
| `results/rpi_results/` | Raspberry Pi 4 measurements, one folder per participant |
| `results/QoE_results/` | Survey answers |
| `SHA256SUMS_*.txt` | Checksums of the SD card images and the source code archive |

## The game

The game is written in C++17. It draws directly to the screen through DRM/KMS, plays sound through ALSA and is controlled with a gamepad. Each participant plays three levels. Each level lasts 90 seconds, in three 30-second stages: light, medium and heavy.

| Level | Test | Main load |
|---|---|---|
| Dungeon | CPU | Calculations on 4 threads |
| Village | RAM | Memory copying, scanning and random reads |
| Night forest | Graphics | Particles and sprites, drawn by the CPU |

The menu has two modes. **Normal Test** (*Normal Test*) shows the FPS and saves nothing. **Player Test** (*Oyuncu Testi*) hides the FPS and the test name from the player and saves the measurements. The menus and reports are in Turkish.

### Try it on a Linux PC

You need CMake, a C++ compiler, pkg-config, and the development files of SDL2, SDL2_image, ALSA and libdrm.

```bash
cd improved_benchmark_game
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/testbench
```

Keyboard controls (PC only): WASD or arrow keys to move, J to shoot or confirm, U for ice, K to teleport, I for the fire ring, P to pause, Esc to go back.

### Install it on a board

The scripts need the Buildroot output folder of the board and its first image. They write to a copy and do not change the original image. Run them inside `improved_benchmark_game/`:

```bash
tools/kart_icin_derle.sh rpi4 <buildroot output folder>
tools/imaja_kur.sh rpi4 raspberrypi_4.img raspberrypi_4_oyun.img
```

For the Orange Pi, use `rv2`, `orangepi_rv2_current_trimmed.img` and `orangepi_rv2_oyun.img`. Write the new image to an SD card, and the game starts when the board boots. If you use a Logitech F310 gamepad, set the switch on its back to **D**.

## Test conditions

| | Orange Pi RV2 | Raspberry Pi 4 |
|---|---|---|
| CPU cores used | 4 of 8 | 4 of 4 |
| CPU frequency | Fixed at 1600 MHz | Fixed at 1600 MHz |
| Linux kernel | 6.6.63 | 6.12.61 |
| Compiler | GCC 13.2.1 | GCC 14.4.0 |
| Vector instructions | Not used | NEON |
| Display | 7-inch HDMI, 1024x600, 60 Hz | Same |
| Power adapter | 5 V / 4 A | Same |

The study was single-blind: participants were not told which board they were playing on. Half of them started with the Orange Pi and half with the Raspberry Pi.

## Results in brief

All 24 participants completed all three tests on both boards. The values below are averages over the participants.

| Test | Average FPS, RV2 | Average FPS, Pi 4 | Input latency, RV2 | Input latency, Pi 4 |
|---|---|---|---|---|
| CPU | 51.1 | 59.8 | 44.4 ms | 41.0 ms |
| RAM | 53.0 | 55.2 | 41.3 ms | 41.5 ms |
| Graphics | 32.1 | 57.2 | 59.3 ms | 40.1 ms |
| Graphics, heavy stage only | 21.7 | 52.0 | 77.6 ms | 38.4 ms |

| Survey question | Pi 4 | RV2 | No difference or undecided |
|---|---|---|---|
| Which one looked smoother? | 17 | 5 | 2 |
| Which one stuttered less? | 18 | 3 | 3 |
| Which one reacted faster to the buttons? | 7 | 7 | 10 |
| Which one ran better when the screen got crowded? | 20 | 3 | 1 |
| Which one would you prefer to play on? | 17 | 5 | 2 |

### Reading the results correctly

- **The GPUs are not measured.** On both boards the CPU draws the game, so the graphics test measures CPU and memory performance.
- **This is not a full-speed comparison.** The RV2 normally uses 8 cores and the Pi 4 normally runs at 1500 MHz.
- **The software is not identical.** The kernel and compiler versions differ, and only the Pi 4 build uses vector instructions.
- **The display limits the frame rate to about 60 FPS.** When both boards reach it, compare the work time per frame instead.
- **Input latency is measured inside the system.** The delay of the USB gamepad and the display panel is not included.

## Data files

File and column names are in Turkish. `oyuncu` means player, `hafif / orta / agir` mean light / medium / heavy, and `genel` means the whole test.

| File | Contents |
|---|---|
| `tum_sonuclar.csv` | All participants and tests of one board in one table |
| `OKU_BENI.txt` | Explanation of the terms (in Turkish) |
| `oyuncuN/oyuncuN_ozet.txt` | Summary of the three tests |
| `oyuncuN/oyuncuN_<test>.txt` | Readable report of one test |
| `oyuncuN/oyuncuN_<test>_saniyelik.csv` | Values for each second |
| `oyuncuN/oyuncuN_<test>_kareler.csv` | Values for each frame |
| `QoE_results/Başlıksız form.csv` | Original survey export |
| `QoE_results/QoE_duzenlenmis.csv` | The same answers with card names A and B replaced by board names |

To compare the two boards (Python 3 only, no extra packages):

```bash
improved_benchmark_game/tools/karsilastir.py RV2=results/orpi_results RPi4=results/rpi_results
```

## SD card images

The images are too large for GitHub, so only their SHA256 checksums are stored here. The Buildroot configurations are in the source code archive described below, not in this repository.

| Checksum file | Image |
|---|---|
| `SHA256SUMS_orpi_rv2.txt` | Orange Pi RV2, before the improved game was installed |
| `SHA256SUMS_rpi_4.txt` | Raspberry Pi 4, before the improved game was installed |
| `SHA256SUMS_orpi_rv2_oyun.txt` | Orange Pi RV2 with the improved game, used in the study |
| `SHA256SUMS_rpi_4_oyun.txt` | Raspberry Pi 4 with the improved game, used in the study |
| `SHA256SUMS_shared_images.txt` | Copies of the four images above, prepared for sharing (`*_root.img`) |
| `SHA256SUMS_source_code.txt` | Not an image: the source code archive `source_code.tar` |

To check an image, put it next to its checksum file and run, for example:

```bash
sha256sum -c SHA256SUMS_rpi_4_oyun.txt
```

### Images prepared for sharing

Zenodo record: [10.5281/zenodo.25817678](https://doi.org/10.5281/zenodo.25817678). It contains the four images, their checksums and the source code archive.

The `*_root.img` files differ from the images above only in the root password. The copies of the two images used in the study are `orangepi_rv2_game_root.img` (from `orangepi_rv2_oyun.img`) and `raspberrypi_4_game_root.img` (from `raspberrypi_4_oyun.img`).

- **Login:** user `root`, password `root`.
- **Serial console (UART):** 115200 baud, on `ttyS0` for the Orange Pi RV2 and `ttyAMA0` for the Raspberry Pi 4. On the RV2, this is the only local way to log in.
- **Tested:** the two game images were written to SD cards and started on the boards. The game and the UART login worked on both.
- **Change this password before you connect a board to a network.** The Orange Pi RV2 image starts an SSH server at boot.
- The checksums are for the uncompressed `.img` files.

### Source code of the images

`source_code.tar` (1.09 GB) is in the same Zenodo record. It contains the source code of the GPL and LGPL software in the images, the kernel and Buildroot configurations, and the boot settings. Its `README.txt` explains the contents and how to rebuild the root file systems.

- **Runtime libraries of the RV2:** glibc 2.38 and the GCC 13.2.1 libraries come from a prebuilt toolchain. Its exact source was not found in public, so the archive has the matching upstream versions.
- **Firmware:** the device firmware in the images has no public source code and is not in the archive.
- **Test game:** its source code is in this repository, not in the archive.

## Third-party assets

The asset packs were downloaded for free. Assets marked CC0 can be used, changed and shared without conditions.

| Used in | Files | Source | License |
|---|---|---|---|
| Both games | `bg.png`, `enemy.png`, `player.png`, `sprites.png`, `maps/` | Kenney, *Tiny Dungeon* ([kenney.nl](https://www.kenney.nl)) | CC0 |
| Improved game | `sprites.png`, `maps/` | Kenney, *Roguelike/RPG Pack* | CC0 |
| Both games | `button.png`, `ui/` panels and buttons | Kenney, *UI Pack - Adventure* | CC0 |
| First game | `hit.ogg` | Kenney, *Impact Sounds* | CC0 |
| First game | `particle.png` | Drawn with code for this project | Part of this project |
| Both games | `font.ttf`, `ui/font*.png` | DejaVu Sans | Bitstream Vera / DejaVu license |
| Improved game | `vurus.wav`, `patla.wav`, `hasar.wav`, `balcik.wav` in `sfx/` | Kenney, *Impact Sounds* and *RPG Audio* | CC0 |
| Improved game | `fx.png`, `music/`, other files in `sfx/` | Generated by the scripts in `improved_benchmark_game/tools/` | Part of this project |

The first game originally used an image from pimen's [*Dark Spell Effect*](https://pimen.itch.io/dark-spell-effect) pack as `particle.png`. Its license allows use but not redistribution, so it was replaced.

## License

No license has been chosen yet, so all rights to the code, data and text of this project are reserved. The third-party assets above keep their own licenses.
