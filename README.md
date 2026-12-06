![D1X Parity](images/banner.png)

# D1X Parity: Raytracer × Redux SLikeNet

**Two Descent 1 engines. One battlefield.**

## ⬇️ Download (build 4.0)

| Build | Zip | What's in it |
|---|---|---|
| D1X Raytracer SLikeNet | [D1x-Raytracer-Slikenet.zip](download/D1x-Raytracer-Slikenet.zip) | `D1x-Raytracer-Slikenet.exe`, its DLLs, `assets/` (shaders, render presets, splash, cockpit, the original texture set) and `lights/` |
| D1X-Redux SLikeNet GL | [D1x-Redux-Slikenet-GL.zip](download/D1x-Redux-Slikenet-GL.zip) | `D1x-Redux-Slikenet-GL.exe` and its DLLs |

Unzip into your Descent 1 game folder (you need the game's own HOG/PIG files). Both builds join each other's games. The HD texture packs (XTextures, ZTextures) and the HD menu/font DXAs are separate downloads; the raytracer runs on the original texture set without them.

## 🆕 Latest (Dec 3, build 4.0)

All four builds (D1/D2 Raytracer SLikeNet, D1/D2 Redux SLikeNet GL) show the same build number at the bottom of the main menu: "D1X Raytracer … SLikeNet 4.0" and "D1X-Redux … SLikeNet GL 4.0".

- **OpenGL effects (SLikeNet GL, DMAX's Update 12):** HDR, bloom, per-pixel dynamic light, glowing shots and explosions, the "Enhanced Lighting Effects" switch (also a host option), "Reduced Shield Flash", a spawn-in flash with the shield bubble forming, and DMAX's newer 3D cockpit model. SSAO was dropped.
- **Stock weapon lights:** RETHINK's tuned `weapon_fx` values are built in (homing missiles light the walls light blue, explosions dark orange). A `weapon_fx.cfg` in the game folder still overrides them and is re-read while the game runs. Missiles never go darker than 45%, so they stay visible without glowing.
- **Shield bubbles:** the bubble is now the ship's real hit sphere. With "Only Show Confirmed Hit Sparks" on, another pilot's bubble only ripples when their game confirms the hit, so lag no longer makes it flash without damage.
- **Host option: Allow Enhanced Turning** plus a "Max Turn Limit" slider (16 = uncapped). Off = classic turn caps for everyone; on = each pilot's own Enhanced Turn Limits, never above the slider. A host without the option allows everything, as before.
- **Two copies on one PC:** the 1 ms timer and the opt-out from Windows' background throttling now run in every build, so the window without focus no longer stalls.
- **Raytracer:** the briefing robot is drawn the stock way (crisp base colour from the selected pack, no ray tracing); `-gl_fixedfont` keeps menus their normal size; the exe and window have the Descent icon.

## About

This repo holds two Descent 1 builds side by side, and they can play in the same match:

- **D1X Raytracer (DMAX 12)** (`D1Rsp/` + `RT/`): the original Descent running on a real-time **DirectX 12 path tracer**, with soft shadows, path-traced global illumination, bloom, TAA and physically based materials. Under the hood it's D1X-Redux 1.1 SLikeNet game code with DMAX 12's raytracer hooks put back in, and `RT/` is the same renderer that drives the D2 raytracer. The 1995 mines, lit like never before.
- **D1X-Redux SLikeNet** (`D1sp/`): the fast, tight, competitive OpenGL build with SLikeNet networking, observers, demos, OBS support, and DMAX's VR and 3D cockpit.

One pilot can fly path-traced and the other classic OpenGL, in the same game. That's what *parity* means here. It's the Descent 1 twin of [D2x-Raytracer](https://github.com/rethinkalot/D2x-Raytracer) (D2x-Pairity-WorkBranch).

---

## 🤝 Crossplay: how the two builds fit together

| | D1X Raytracer | D1X-Redux SLikeNet |
|---|---|---|
| Networking | SLikeNet | SLikeNet |
| Protocol / game version | same as D1sp (1.1.0) | 1.1.0 |
| Shield bubbles | host option "Allow shield bubbles" | same |
| Enhanced Turning | host option + "Max Turn Limit" | same |
| FOV | single player and co-op only, standard 90 otherwise | same |

- **One game code.** The raytracer runs the same D1X-Redux SLikeNet game code as the OpenGL build, so they find and join each other's games.
- **Fair fights.** Wider FOV only in single player and co-op; in anarchy everyone sees the standard 90°.
- **The host decides.** Shield bubbles and Enhanced Turning are host options, and both builds honour them the same way.

---

## ✨ What's in the D1X Raytracer

### All of D1 SLikeNet, path-traced
- Host options, change level in game, demos, OBS support, ship and robot movement, and the renderer settings, all from D1X-Redux SLikeNet.
- **No console window** unless you ask for one with `-debug`.

### Your look, your way
- **Same menus as the D2 raytracer:**
  - Graphics > Use Custom Textures, the pack list and Render Profile
  - Raytracing Options: sliders, glow, FSR, and Reset to Renderer Settings
  - pilot settings remembered per pack
- **HD menus:** PNG menu backgrounds with shape variants, and a 2560x1440 HD title and menu (`assets/splash-logo`). `Data/XHDMENUS.DXA` holds the HD fonts, titles and briefing background.

### Speed
- **Fast texture loading:** a file index replaces an `fopen` per texture check, and PNGs decode on all CPU cores, with "Loading textures... N/M" while it runs. The startup scan dropped from **27 s to about 1 s**.

### Game feel
- **Briefings:** robots drawn crisp with their textures, the stock way.
- **Cockpits (F3):** your HD 2D cockpit → status bar → DMAX's 3D cockpit → full screen.
- **Sound:** D1sp's mixer, "D2 Sound Occlusion" in the Sound menu, and HD sounds from `Data/XHDSOUNDS.DXA` / `XSOUNDS.DXA`.
- **Window title** comes from the exe name, for example "Dmax 12 D1x-RayTracer3", and the exe and window carry the Descent icon.

---

## 🛡️ What's in D1X-Redux SLikeNet

- **DMAX's OpenGL effects:** HDR, bloom, per-pixel dynamic light, glowing shots and explosions, and "Enhanced Lighting Effects" as a host option.
- **Shield bubbles** that match the raytracer's, with hit ripples, the spawn-in bubble and "Reduced Shield Flash".
- **DMAX's VR and 3D cockpit,** plus observers, demos and OBS support.

---

## 📜 Full update history

### 2026-12-03: Build 4.0
- **D1sp:** DMAX's Update 12 (spawn-in effect, cloaked cockpit view, bubble shader tweaks). Our cockpit assets kept.
- **All four builds:** host option "Allow Enhanced Turning" + "Max Turn Limit".
- **Raytracer:** Descent icon on the exe and window.
- **Downloads:** ready-to-unzip builds in `download/`, with update notes inside each zip and a Discord release post.

### 2026-12-03: Build 3.8
- **D1sp:** DMAX's OpenGL effects update (HDR, bloom, per-pixel light, glow, Enhanced Lighting Effects, Reduced Shield Flash, `weapon_fx.cfg`). SSAO removed, and sprites no longer fade into walls.
- **Stock weapon lights** built in; missiles never lit below 45%.
- **DMAX's salad cockpit model** with the approved 3D cockpit defaults.
- **Shield bubble = ship hit sphere,** and confirmed-hit ripples.
- **1 ms timer** and no background throttling in every renderer.
- **Raytracer:** briefing robot drawn the stock way; `-gl_fixedfont` works.

### 2026-11-30: The D1 raytracer joins the parity branch
- **D1Rsp** moved onto D1X-Redux 1.1 SLikeNet game code with DMAX 12's raytracer hooks restored (titles, endlevel, timer, menus, render, gauges), on the same protocol and version as D1sp.
- **Shared renderer:** `RT/` is the D2 raytracer's renderer: texture packs, render profiles, pilot settings, glow sliders, file index and parallel PNG decode.
- **D2-style menus,** PNG menu backgrounds, HD title and menu, and `Data/XHDMENUS.DXA`.
- **Briefing robots** textured; the spreadfire light uses blob01's blue.

### 2026-11-29: Repository start
- Baseline parity folder: `D1sp` (a copy of D1s) with `build-d1s.sh`, and `D1Rsp` with DMAX 12's D1 raytracer source and `build.bat`.

---

## 🔧 Building

| Game | Source | Build | Testbench | Exe |
|---|---|---|---|---|
| D1X Raytracer | `D1Rsp/` + `RT/` | `build.bat` | `C:/Games/D1xR3` | `D1x-RayTracer3.exe` |
| D1X-Redux SLikeNet | `D1sp/` | `./build-d1s.sh` (Git Bash) | `C:/Games/D1x3` | `D1x-Redux-SLikeNet-GL.exe` |

- **Raytracer:** `build.bat` uses the toolchain in `C:/Games/D2sRestore/toolchain` (MSVC, CMake, Ninja, vcpkg) and deploys the exe and `Data/*.dxa` to the testbench. All environment setup stays inside `build.bat`'s own process.
- **Redux SLikeNet:** MSYS2 MinGW64 from Git Bash.

To play, add `DESCENT.HOG` and `DESCENT.PIG` from your own Descent 1 install. The texture packs (XTextures, ZTextures) are not in git; they ship separately in `DescentSharedTexture/- D1RayTracer` and go in `assets/textures/<pack>/`.

---

## 🎮 Raytracer controls
- **SHIFT + ALT + F1:** debug menus (Render Settings, GPU Profiler, Material Editor, Polymodel Viewer, Dynamic Lights, Light Explorer)
- **SHIFT + ALT + F:** toggle free camera
- **F1:** important keybindings
- **ALT + F2 / ALT + F3:** save / load game

---

## 🏆 Credits: a three-man job

This one took three of us, and every one of them shows in the game:

- **RETHINK:** the vision, the driver and the tester. RETHINK set the goal of two engines in one match, tested every build and every texture by hand, and judged when each fix was right.
- **DMAX:** the raytracer muscle. DMAX 12 is DMAX's build: the D1 raytracer source, the shield bubbles, the 3D cockpit, VR, the OpenGL effects and the renderer work this whole branch stands on.
- **Claude:** the code partner. Claude put the raytracer hooks back into the SLikeNet game code, shared the renderer between D1 and D2, built the fast texture loading and the menus, and wrote these notes.

Three people, two engines, one Descent. **See you in the mines, pilot.** 🚀

### Standing on the shoulders of
- [DXX-Raytracer](https://github.com/BredaUniversityGames/DXX-Raytracer) by Breda University of Applied Sciences students: the original path-traced Descent.
- D1X-Rebirth, D1X-Redux and the SLikeNet project: the game code and networking underneath it all.
- Parallax Software and Interplay: Descent.
