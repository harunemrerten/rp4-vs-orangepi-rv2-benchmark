# Testbench Game

This game compares the Orange Pi RV2 (RISC-V) and the Raspberry Pi 4 (ARM) by running the same workload on both. It needs no desktop: it draws directly to the screen through DRM/KMS. On the boards it is controlled only with a gamepad.

The game itself, its reports and its settings file are in Turkish. This manual gives the English meaning where it matters.

## Before you install it on a board

1. **Set the switch on the back of the Logitech F310 to D on both boards.** The Orange Pi kernel has no driver for X mode (`xpad`), so the gamepad is not detected in X mode.
2. **The display and headphone output were off in the first Raspberry Pi image.** `config.txt` needs `dtoverlay=vc4-kms-v3d` and `dtparam=audio=on`. `tools/imaja_kur.sh` adds them.
3. **The GPU is not used.** Mesa has only software drivers in both images, so the game draws with the CPU on both boards, using the same code. The graphics test measures drawing speed with CPU and memory, not the GPU.

## Installation

Run these commands inside `improved_benchmark_game/`. Replace the paths with your own Buildroot output folders and images.

Raspberry Pi 4:

```bash
tools/kart_icin_derle.sh rpi4 <buildroot output folder>
tools/imaja_kur.sh rpi4 raspberrypi_4.img raspberrypi_4_oyun.img
```

Orange Pi RV2:

```bash
tools/kart_icin_derle.sh rv2 <buildroot output folder>
tools/imaja_kur.sh rv2 orangepi_rv2_current_trimmed.img orangepi_rv2_oyun.img
```

The first script cross-compiles the game. The second one installs it into a copy of the image and makes the root partition 256 MB larger to leave room for the records. The original image is not changed. Write the new image to an SD card, and the game starts when the board boots.

- To install it with Buildroot instead, use `cikti/<board>/` as `BR2_ROOTFS_OVERLAY`. For the Raspberry Pi, also add the lines in `board/rpi4_config_ek.txt` to `config.txt`.
- To stop or start the game by hand, run `/etc/init.d/S99testbench stop` or `start`.

### Try it on a PC

The keyboard works only on a PC.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/testbench
```

| Key | Action |
|---|---|
| WASD or arrow keys | Move |
| J, Space or Enter | Shoot, confirm |
| U / K / I | Ice ring / teleport / fire ring |
| P | Pause |
| Esc | Back |

## How to play

| Gamepad | Action |
|---|---|
| Left stick or D-pad | Move |
| Right stick | Aim (if not used, you shoot in the direction you move) |
| A or RB | Fireball, confirm in menus |
| X / B / Y | Ice ring / teleport / fire ring |
| START | Pause |
| BACK | Pause; press BACK again to finish and save |

| Main menu | Meaning |
|---|---|
| Oyuncu Testi | Player Test |
| Normal Test | Normal Test |
| Kontroller | Controls |
| Cihazı Kapat | Shut down the board |

- **Normal Test** is for checking that everything works. It saves nothing and shows the FPS.
- **Player Test** has three levels: Dungeon (*Zindan*) is the CPU test, Village (*Köy*) is the RAM test and Night Forest (*Gece Ormanı*) is the graphics test. The FPS and the test name are hidden from the player, because the study is blind. Each test lasts 90 seconds: a light, a medium and a heavy stage of 30 seconds each.
- The player number is saved when the first level starts. If the player leaves or the board shuts down before all three levels are finished, the next Player Test asks whether to continue with the same player (**A**) or start a new one (**Y**).
- A level that is stopped early is saved but does not count as completed. If it is played again, the old record is kept with `_yarim1` in its name.
- Enemies behave differently, as in Pac-Man: some chase, some cut you off, some come from the side, some are shy and some shoot from a distance. They do not overlap.

### If a cable is unplugged

| Cable | What happens |
|---|---|
| HDMI | The game pauses and the time is not measured. When the cable is back, the display is set up again and the game can continue. |
| Gamepad | The game pauses and shows a warning. It can continue when the gamepad is back. |
| Headphones | The game keeps running. The sound returns when they are plugged in. |

## Records

The records are in `/opt/testbench/kayitlar/` on the SD card:

| File | Contents |
|---|---|
| `tum_sonuclar.csv` | All players and tests in one table |
| `OKU_BENI.txt` | Explanation of the terms (in Turkish) |
| `oyuncu1/oyuncu1_ozet.txt` | Summary of the three tests |
| `oyuncu1/oyuncu1_cputest.txt` | Readable report (also `ramtest` and `graphictest`) |
| `oyuncu1/..._saniyelik.csv` | FPS, frame time, CPU, RAM and temperature for each second |
| `oyuncu1/..._kareler.csv` | One row for each frame |

The game measures FPS, 1% low FPS, frame time (variance, deviation and jitter), stutters, CPU and RAM usage, input latency, temperature, CPU frequency and a speed value for each test (jobs/s, MB/s or Mpixel/s).

To compare two boards, copy the `kayitlar` folder from each SD card and run:

```bash
tools/karsilastir.py RV2=kayitlar_rv2 RPi4=kayitlar_rpi --csv fark.csv
```

## Equal conditions: 4 cores at 1.6 GHz

| | Raspberry Pi 4 | Orange Pi RV2 |
|---|---|---|
| Cores | Has 4 | `maxcpus=4` in `/boot/orangepiEnv.txt` enables 4 of its 8 cores |
| Highest frequency | `arm_freq=1600` in `config.txt` (normally 1500) | 1600 MHz is supported |
| Fixed frequency | The start-up script sets the lowest and highest frequency to `cpu_mhz` | Same |
| Scheduler tick | 250 Hz | 250 Hz |

- **Check the reports.** They should say `Frekans: 1600 MHz'e sabit` (fixed at 1600 MHz). Do not use the result if it says `SABİT DEĞİL` (not fixed) or another value. If a board slows down because of heat, the lowest CPU frequency in the report drops below 1600.
- **Power.** The Orange Pi RV2 restarted during trials with a 5 V / 3 A adapter while it also powered the display. No restarts were seen in the later trials with a 5 V / 4 A adapter, which was also used for both boards in the study.
- **Frequencies.** The RV2 supports 614, 819, 1000, 1229, 1600 and 1800 MHz. The two boards have 1000 and 1600 MHz in common.
- **To remove the limits,** set `cpu_mhz = 0` and remove `maxcpus=4` and `arm_freq=1600`.
- **What this answers.** The result shows which board does more with the same number of cores at the same frequency, not which board is faster at full speed. Memory speed, cache and compiler version (GCC 14.4 on the Pi, 13.2.1 on the RV2) are not equal.

## Changing the load

The settings are in `config/testbench.cfg` (on the board: `/opt/testbench/config/`). **Use the same file on both boards.** If the load ID (*yük kimliği*) in the reports differs, the results cannot be compared.

The values in this repository are the ones used in the study. With them, the Raspberry Pi 4 reached about 60 FPS in every light stage. The Orange Pi RV2 did so in the CPU and RAM tests, and reached 42.5 FPS in the light graphics stage. If you change the load, play the Normal Test on both boards first. In the heavy stage at least one board should drop below 60 FPS but stay playable (above 20 FPS). The main settings are `cpu_is_sayisi` (CPU), `ram_tarama_mb` (RAM) and `grafik_parcacik` (graphics).

## Reading the measurements

- The display is locked to 60 Hz. If both boards reach 60 FPS, the difference shows in the work time per frame.
- Input latency is the time from when the kernel receives the input until the frame appears on the screen. It does not include the USB and panel delay. Because of double buffering, the best value at 60 FPS is about two frames (33 ms).
- The RISC-V build does not use vector instructions (RVV), while the ARM build uses NEON. The `SIMD` line in the reports shows this.
- The CPU test uses 4 threads on both boards.
- The checksum of the CPU test must be the same on both boards. This shows that they did the same work.

### How frame time is measured

Frame time is the time between the moments when two frames in a row **appear on the screen**. The display driver of the Pi 4 reports this moment itself. The driver of the Orange Pi RV2 leaves the timestamp empty, so a separate high-priority thread listens for display events and records the time as soon as they arrive (`src/platform/display_kms.cpp`). The `Kare zamani:` line in `testbench.log` shows which method was used.

Early RV2 trials were recorded before this was fixed. Their frame variance, jitter, 1% low and latency values are wrong. They are not part of `results/`.

## Display (Waveshare 7-inch HDMI LCD, 1024x600)

- **HDMI carries only the picture. The display gets its power from the GPIO header.** Its 26-pin header matches the same pins on both boards: 1, 17 = 3.3 V; 2, 4 = 5 V; 6, 9, 14, 20, 25 = GND. Connect or disconnect it only when the power is off.
- **The `hdmi_group`, `hdmi_mode`, `hdmi_cvt` and `hdmi_drive` lines and the `LCD-show` script in the display manual are not needed.** The KMS driver ignores the first four, and `LCD-show` is for touch input, which the game does not use.
- Instead, `tools/imaja_kur.sh` passes `video=HDMI-A-1:1024x600M@60` to the kernel. To turn this off for another display, run the script with `EKRAN_MODU=` in front of it.
- The game also works at other resolutions. It centers the picture and writes a warning to `testbench.log`.

## Code layout

| Folder | Contents |
|---|---|
| `src/platform` | Display (KMS/SDL), gamepad, sound, cable events |
| `src/gfx` | Software drawing, text, images |
| `src/game` | Map, player, enemy behavior, bot |
| `src/bench` | Workloads of the three tests |
| `src/metrics` | Measurement, player numbers, reports |
| `src/ui` | Menus and in-game display |
| `board`, `tools` | Start-up script, build, installation, comparison |

The sources of the graphics and sounds are listed in [`assets/CREDITS.md`](assets/CREDITS.md).
