# FIFA 10 for PC

FIFA 10, the Xbox 360 game, running natively on Windows. The game's own code is statically recompiled with
[ReXGlue](https://github.com/rexglue/rexglue-sdk) and drawn by [ReGPU](third_party/ReGPU) on Direct3D 12.

![Kick-off in FIFA 10 on PC](docs/img/match.jpg)

## Play it

**[Download the ready build and see how to play](https://nobkonline.com/fifa10/how-to-play/)** (Windows 10 / 11).
The same file is under [Releases](https://github.com/ChunchunQ/fifa10-pc/releases).

**You need your own FIFA 10 disc for Xbox 360** (Europe, with English, Dutch, Swedish, Norwegian and Danish) and a legal copy made from it.
This project contains no game files. Please do not ask for them here.

The ready build is the whole port: online play, the settings panel (F1), Turkish texts and automatic updates. **This repository is the port
without those parts**, so what you build from it runs offline: Kick-Off, Manager Mode, Be a Pro, tournaments, Virtual Pro and the arena.

## What it does

- **Online multiplayer is back** (in the ready build), through [NOBK Online](https://nobkonline.com/fifa10/): head to head matches, Online Team
  Play, Pro Clubs, friends leagues and lobbies, in the game's own menus, with rankings and statistics on the site. The two PCs of a match talk
  to each other directly. An account is free.
- Up to 4K and 240 FPS. Game speed stays the same at every frame rate; cutscenes and replays are no longer held at 30 / 40 FPS.
- 21:9 and 32:9 fill the whole screen, with the score, the names and the radar in the middle.
- NVIDIA DLSS, DLAA and DLSS 5 neural rendering, AMD FSR, MSAA and anisotropic filtering.
- PlayStation buttons or your keyboard keys in the game's own menus.
- The first start prepares everything for your graphics card behind a progress screen, so the matches do not stop for it.

In a match, straight from the game:

| | |
|---|---|
| ![A shot in the box](docs/img/play_1.jpg) | ![Goal: Keane, 29 minutes](docs/img/play_2.jpg) |
| ![A free kick from behind the goal](docs/img/play_3.jpg) | ![Defending](docs/img/play_4.jpg) |

DLSS 5 off and on, the same frame:

![DLSS 5 off and on: Rooney](docs/img/dlss5_1.jpg)
![DLSS 5 off and on: Cech](docs/img/dlss5_2.jpg)

A 21:9 screen:

![A match in 21:9](docs/img/wide_1.jpg)
![A chance in 21:9](docs/img/wide_3.jpg)
![The arena in 21:9](docs/img/wide_2.jpg)

The ready build's main menu, and its settings panel (F1) over a match:

![The main menu of the ready build](docs/img/main_menu.jpg)

| | |
|---|---|
| ![The settings panel of the ready build](docs/img/f1_panel.jpg) | ![The title screen](docs/img/title.jpg) |


## Build it

See [BUILDING.md](BUILDING.md).

| Path | What |
|---|---|
| `src/` | the app and the game fixes (frame rate, wide screens, match display, sound); `src/offline/` paths and settings |
| `config/`, `fifa10_manifest.toml` | ReXGlue codegen configuration |
| `regpu/` | the renderer plugin for this game: boot screen, shader finder, shader fixes, button icons |
| `third_party/ReGPU/` | ReGPU (Direct3D 12) with the changes the port needs |
| `tools/` | build scripts and a disc image extractor |

Settings are in `fifa10.toml` beside `fifa10.exe`, for example:

```toml
fifa10_render = "auto"           # auto, 720p, 1080p, 1440p, 4k
fifa10_frame_rate = 60           # 30, 60, 120, 144, 165, 180, 240
fifa10_vsync = true
fifa10_wide = "full"             # full, 16:9
mnk_mode = false                 # true: play with the keyboard
fifa10_button_icons = "auto"     # auto (your keys when the keyboard plays), xbox, ps, kb
fifa10_msaa = 1                  # 1, 2, 4, 8
fifa10_upscaler = "off"          # off, dlaa, dlss_quality, dlss_balanced, dlss_performance, fsr_native, fsr_quality, ...
fifa10_neural = "off"            # DLSS 5: off, on (fast), full; needs NVIDIA's nvngx_dlssnr.dll beside the exe and an RTX card
```

## Credits and licences

- This port: MIT ([LICENSE](LICENSE)).
- Parts of `src/` (sound, the Xenos renderer's defaults) come from [road07/fifa07-recomp](https://github.com/road07/fifa07-recomp), MIT.
  The XMA decoder in `src/xma_fix` is Xenia's and ReXGlue's, BSD.
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), BSD. ReGPU, MIT. The glue in `regpu/` builds on Glue2GPU, MIT.
- The game links FFmpeg from the ReXGlue SDK, LGPL 2.1. Licence texts: [docs/licenses](docs/licenses).

FIFA 10 is a trademark and copyright of Electronic Arts and its licensors. This project is not affiliated with or endorsed by them.
