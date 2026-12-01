# D1X Parity: Raytracer × Redux SLikeNet

**Two Descent 1 engines. One battlefield.**

This repo holds two Descent 1 builds side by side, so they can play in the same match. It is the Descent 1 twin of [D2x-Raytracer](https://github.com/rethinkalot/D2x-Raytracer) (D2x-Pairity-WorkBranch).

- **D1X Raytracer** (`D1Rsp/` + `RT/`): Descent 1 on DMAX 12's DirectX 12 path tracer, with soft shadows, path-traced global illumination, bloom, TAA and physically based materials. The game code is D1X-Redux 1.1 SLikeNet with the raytracer hooks put back in. `RT/` is the same renderer as the D2 raytracer.
- **D1X-Redux SLikeNet** (`D1sp/`): the OpenGL build with SLikeNet networking, observers, demos, OBS support, DMAX's VR and 3D cockpit.

## Crossplay

| | D1X Raytracer | D1X-Redux SLikeNet |
|---|---|---|
| Networking | SLikeNet | SLikeNet |
| Protocol / version | same as D1sp (1.1.0) | 1.1.0 |
| FOV | single player and co-op only, standard 90 otherwise | same |
| Shield bubbles | host option "Allow shield bubbles" | same |

## What the D1 raytracer has

- **All D1 SLikeNet features:** host options, change level in game, demos, OBS, console window fix (`-debug` opens one), ship movement, robot movement, renderer settings.
- **Same menus as the D2 raytracer:**
  - Graphics > Use Custom Textures, pack list and Render Profile
  - Raytracing Options (sliders, glow, FSR, Reset to Renderer Settings)
  - pilot settings remembered per pack
- **HD menus:** PNG menu backgrounds with shape variants. The HD title and menu are 2560x1440 PNGs (`assets/splash-logo`). `Data/XHDMENUS.DXA` holds the HD fonts, titles and briefing background.
- **Fast texture loading:** a file index replaces an `fopen` per texture check, and PNGs decode on all CPU cores, with "Loading textures... N/M" while it runs. The startup scan dropped from 27 s to about 1 s.
- **Briefings:** robots are drawn with their textures, in plain base colour.
- **Window title** comes from the exe name, for example "Dmax 12 D1x-RayTracer3".
- **Sound:** D1sp's mixer. "D2 Sound Occlusion" is in the Sound menu, and HD sounds come from `Data/XHDSOUNDS.DXA` / `XSOUNDS.DXA`.
- **Cockpits (F3):** your HD 2D cockpit → status bar → DMAX's 3D cockpit → full screen.

## Building

- **Raytracer:** run `build.bat`. It uses the toolchain in `C:/Games/D2sRestore/toolchain` and deploys `D1x-RayTracer3.exe` and `Data/*.dxa` to `C:/Games/D1xR3`.
- **SLikeNet:** run `./build-d1s.sh` from Git Bash (MSYS2 MinGW64). It deploys to `C:/Games/D1x3`.

You need your own `DESCENT.HOG` / `DESCENT.PIG`. The texture packs (XTextures, ZTextures) are not in git. They ship separately in `DescentSharedTexture/- D1RayTracer` and go in `assets/textures/<pack>/`.

## For DMAX

The patches against the DMAX 12 D1 source are in the D1-Raytracer-Patches-for-DMAX folder:
- 000: everything
- 001: texture loading, window title, no console window
- 002: briefing robot textures
- 003: briefing robots in base colour
