# ReXGlue trial for From Dust

**Adopted as main on 2026-12-18.** The trial branch `rexglue-trial` was renamed to `main`
(worktree `..\From Dust ReXGlue`). The old XenonRecomp main became `xenonrecomp-legacy` (tag
`xenonrecomp-final` at 8888c2f); its checkout `..\From Dust Recomp`, with its uncommitted
work, was left as it was and still holds the game files. Below is the trial record as written
during the trial; "main" in it means the XenonRecomp build. Dates: 2026-12-17/18.

## Verdict in short

- **Boots and plays**: all 7 XEX images recompile and load; title, menu, Map 1 intro
  cinematic, the Breath sequence and the god-view tutorial all run, from the player's STFS
  package directly. No hard blocker.
- **God view is not washed out white** under ReXGlue. It is dark (Map 1 is a night scene,
  confirmed by a Xenia Canary screenshot of the same tutorial step) with correct colours,
  the tribe, the Breath trail, the tutorial panel and icons. So the white-out on main comes
  from **our runtime**, not from the game's shaders or data.
- **Terrain fixed with a small SDK patch (2026-12-18)**: stock ReXGlue drew the landscape as a
  flat plane (no sea, sand or ridges). Cause: its resolve ignores the destination number
  format, so the game's 16_16 heightfield resolves (signed integer, exp bias 10) were packed
  as unsigned 0..1. Copying them raw fixes it: sea, shore, dunes and ridges now match the PC
  intro video and Xenia Canary. See "SDK patch" below.
- **Recommendation: switch to ReXGlue** (revised 2026-12-18; see the end).

## SDK

- Version: **ReXGlue SDK v0.15.0** (latest release, 2026-12-13), prebuilt in
  `D:\Game_Projects\Recomps\_Tools\rexglue-sdk-0.15.0`; source for reading at
  `_Tools\rexglue-sdk-src` (tag v0.15.0, commit 0a5135f). No newer version was needed.
- Licences: SDK libraries BSD-3-Clause (runtime derived from Xenia, BSD); the `rexglue` CLI
  itself is GPL-2.0-or-later (it links binutils' ppc-dis). Generated code is ours.
- Issues #602 (Partition1 guest paths) and #604 (function table overlapping the next module)
  were filed about this very game and fixed in v0.12.0 (PRs #603, #605). Both fixes are used.
- Compiler: the docs ask for Clang 22 on Windows; VS 2022 Build Tools' Clang 19.1.5 built
  everything without problems. CMake 4.4.4, Ninja via the generated presets.

## Commands

```powershell
# 1. project (run once; manifest is committed)
rexglue init --project-name fromdust --xex-path "../From Dust Recomp/game/Default.xex" --game-root "../From Dust Recomp/game"
rexglue init module ...   # x6, guest paths game:\<Name>.xex and game:\AInative\bin\dll\dustai.x360.f.xex
# 2. codegen (11 s for all 7 images, ~150 MB in generated/, git-ignored)
rexglue codegen fromdust_manifest.toml
# 3. build (thin wrapper around the generated CMake presets)
./build.ps1            # Release; REXGLUE_SDK overrides the SDK path
# 4. run in a 960x540 window, drive it with a script, take window screenshots
./run.ps1 <run name> scripts/god5.txt [--extra.setting=value ...]
```

`run.ps1` passes `--title.game_root=<STFS package>` (`$env:FROMDUST_GAME` overrides),
`--ui.fullscreen=false --ui.resolution=960x540 --hid.mnk_mode=true`, and puts logs under
`runs/<name>`. Input and screenshots come from `tools/drive.cpp` (C++/Win32, SendInput +
`PrintWindow(PW_RENDERFULLCONTENT)` + WIC PNG); build line is at the top of the file.

Game files stay in the main checkout (`game/` extracted XEXs for codegen, `from_Dust` STFS
package for running). Nothing from the game and no generated code is in Git (`.gitignore`).

## What was needed

| Item | Detail |
|---|---|
| Images | Default 0x82000000 (size 0x6F0000), GalileoKernel 0x88100000, GalileoTexture 0x88300000, GalileoPathfind_9_9 0x88480000, GalileoSimulatorWater 0x88500000, GalileoSimulatorWater_9_9 0x89180000, dustai 0x8A000000 |
| Function table | at image_base + image_size by default, size (code_size + 0x10000) * 2. Pathfind's default table (0x884E0000 + 0x32520) runs into SimulatorWater, so `function_table_base = 0x88600000` (the #604 fix) |
| Codegen | no manual function sizes, entry points or jump-table hints needed; no validation errors; 2 warnings (bdzf at 8221C2A0/8221C2B0 branching out of the function to 8221C3D4) |
| Functions | Default 22,429, dustai 22,940, GalileoKernel 1,004, SimWater 428, SimWater_9_9 399, Pathfind 333, Texture 320 = **47,853** (our XenonRecomp port: 49,145) |
| License | `kernel.license_mask` defaults to 0, which runs the game as the XBLA trial ("Unlock full game" in the menu). `src/main.cpp` sets 1 at the title settings layer. The value must be decimal (`0xFFFFFFFF` is rejected). |
| Trial profile blob | After runs in trial mode, the full game said "storage device contains a file that is corrupted". Cause: the title profile setting 0x63E83FFF written by the trial runs (`out/.../user/58410A91/profile/User/63E83FFF`). Moving it aside (kept in `runs/saved-trial-profile`) fixed it; the full game then shows the autosave notice and the full menu (Play, Memory of the Tribe, Leaderboards, Achievements, Help & Options, Exit). Later runs showed it is not limited to trial mode: it was a thread race, fixed in "Fixed: storage device ... corrupted" below. |
| Input | keyboard reaches the game only with `--hid.mnk_mode=true` (Return = START, Space = A, Q = LT, L = X, WASD = left stick, arrows = right stick) |
| Screenshots | the swap chain is sized by `--ui.resolution`; with the window at the same size `PrintWindow` captures exactly the game, and never another window |

Harmless log noise: `no mount covers 'GalileoKernel.xex'` (etc.) for each module (they still
load), `unimplemented: XGI 0x000B0071` (ReXGlue returns success; our runtime fails the
request), one XMA unknown register write.

## Runs

`scripts/god5.txt`: title -> START -> menu -> (autosave notice) -> Play -> New story -> skip
intro -> Map 1 cinematic (80 s) -> hold LT twice for the Breath sequence -> god-view tutorial,
then shots every 10 s while closing panels with X. About 5 minutes per run.

| Run | Settings | Result |
|---|---|---|
| full4 | defaults (D3D12) | title, menu, Map 1, god view, "The sea has destroyed our path" and "build a bridge of earth" tutorial steps |
| rb1 | `--gpu.xenos.readback_resolve=full` | identical image |
| vk1 | `--gpu.driver=vulkan` | identical (same flat terrain, same colours) |
| rov1 | `--gpu.d3d12.render_target_path=rov` | identical (adapter reports ROV support) |

Problem met on the way: when nobody had touched the machine for a while, Windows' foreground
lock kept the game window from taking focus, so no keys arrived and the run stayed on the
title. `drive` now taps Alt before `SetForegroundWindow` and warns if the window is still
not in front.

## God view

Same moment in three renderers (tutorial step "The sea has destroyed our path. We are stuck.
Help us reach the passage!"):

- **Xenia Canary** (game-compatibility issue xenia-canary/game-compatibility#1165,
  "state-gameplay", Canary build 23b79f2, July 2026: "long standing issues with game
  stability and missing terrain now fixed"): night scene, dark blue sky and sea with waves,
  sand-coloured dunes lit by the tribe's light, jagged rock ridges, the white Breath trail,
  the red path line, the panel at the top right.
- **ReXGlue (runs/full4 k08, k10)**: night scene with the same colours and lighting, tribe,
  Breath, red path line, icons and panel all right. The big rock meshes are there, but the
  terrain around them is a **flat dark plane**: no dunes, no ridges, no waves. Nothing is
  white.
- **Our runtime (main, build/runs/seq1/q08)**: the same panel, with large washed-out white
  wedges and ribbons over the scene.

So ReXGlue proves the game's shaders and data can produce a correct, dark, coloured god
view on a Xenia-style GPU path: the **white-out is ours**. ReXGlue also shows the next
problem we will hit once the white is gone: the terrain heights.

### Why ReXGlue's terrain is flat (evidence)

Main's notes (docs/BLOCKERS.md item 1) show the terrain heights come from a GPU chain whose
root is a CPU-written **16_16** heightfield (0AB32000 / 0AC32000), passed through render
targets and resolves into 01FD2000 (tf19), which the terrain shaders read.

Xenos' 16_16 EDRAM format has a range of -32..32. Upstream Xenia (and so ReXGlue) clamps
16_16 / 16_16_16_16 EDRAM values to **-1** when unpacking them in the resolve shaders.
Canary commit 2eea146b (2026-03-03, "Fix k_16_16 and k_16_16_16_16 EDRAM packing clamping",
corrected by 16d2cc05) changed that clamp to -32, with the comment that the -1 clamp
"destroyed negative values in [-32, -1], causing water/heightmap surfaces to bias upward"
(xenia-project/xenia#2136). Counting the float constants in the compiled resolve shaders:

| `resolve_full_32bpp_cs` (DXBC) | -1.0f | -32.0f | 32/32767 |
|---|---|---|---|
| Canary before 2eea146b | 48 | 0 | 48 |
| Canary at 2eea146b | 0 | 48 | 48 |
| ReXGlue v0.15.0 | 48 | 0 | 48 |

ReXGlue ships these shaders as bytecode only (no `.xesli` source), so the fix cannot simply
be rebuilt there. Further Canary GPU commits before the July report that may matter:
d119505 (integer num_format texture fetch scaling, 8_8_8_8_GAMMA resolves), e20f269 (GPU
registers at hardware reset defaults), 9781a75 (stale texture state after invalidation).
The flat terrain is the same on D3D12 RTV, D3D12 ROV, Vulkan and with full resolve readback, so it is not a backend setting. Not tested further: patching the SDK was out of scope for this trial.

## First recommendation (2026-12-18 morning, superseded below): keep as a reference only

Not switch, because:

- ReXGlue's god view is not right either (flat terrain); switching would trade our white-out
  for a known Xenia bug in shader bytecode we cannot rebuild from the SDK source.
- Our port already plays the same content, has 1,292 more functions found, and its
  runtime is ours to change; the remaining god-view bug is now localised to our runtime.
- ReXGlue's runtime is under active development (0.12 -> 0.15 in weeks); a later version
  may pick up Canary's GPU fixes. Re-check at each release: run `./run.ps1 <name>
  scripts/god5.txt` and compare with the Canary shot.

Not drop, because it is a cheap, working oracle: it boots the same package in a few
minutes, and its Xenos code (BSD) can be read side by side with ours for every GPU question.

## Proposals for main (not applied)

1. **Hunt the white-out in our runtime, not the game.** ReXGlue draws the same frame
   without white, so compare our handling of the terrain-family draws (55E31353, 4577176F,
   904DCB74, D6D3A457) and their inputs with ReXGlue's: blend state, the 16_16 render-target
   format and its host format, and the refraction read of the scene in 4577176F.
2. **16_16 range**: main already stores 16-bit fixed targets as 32-bit float and clamps to
   ±32 in the resolve copy shader. Keep that (it is what Canary does) and make sure the
   *unpack* side (EDRAM -> texture, render-target transfers) never clamps to -1.
3. **Depth-to-colour clear order**: main has an uncommitted, unverified edit in
   `runtime/gpu/d3d11/xenos_backend.cpp` (XDK depth clear channel order). Compare it with
   ReXGlue's `render_target_cache.cpp` before keeping it.
4. **XGI 0x000B0071**: ReXGlue returns success; our runtime fails it. Harmless here, but
   matching would remove a difference when comparing logs.
5. **Canary GPU commits** listed above are worth reading for our Xenos backend too.
6. **Profile load race**: if main ever shows the "corrupted file" notice at the title, it is
   probably the same race (see "Fixed: storage device ... corrupted"); the same wait in
   `sub_8257EE50` (state 1 -> wait) would fix it there.

## Files

- `fromdust_manifest.toml` – project and the 6 extra modules, pathfind table base.
- `CMakeLists.txt`, `CMakePresets.json`, `src/fromdust_hooks.cpp` – generated by `rexglue init`; the hooks file holds the profile-race fix.
- `src/main.cpp` – title app; full-game license mask.
- `build.ps1`, `run.ps1`, `tools/vsenv.ps1` – thin PowerShell wrappers.
- `tools/drive.cpp` – input and screenshot driver (C++).
- `tools/profile_dump.cpp`, `tools/profile_inflate_check.cpp`, `tools/profile_repack.cpp` - profile blob analysis (C++).
- `tools/patch_resolve_clamp.cpp`, `tools/build_sdk.ps1`, `patches/rexglue-sdk-0.15.0-raw16.patch` – the patched SDK.
- `tools/sampler.cpp` – sampling profiler (C++, DbgHelp); see "Profile and simulator speed-up".
- `scripts/speed.txt`, `scripts/simspeed.txt`, `scripts/videospeed.txt` – game speed checks at different frame rates.
- `tools/levels.ps1` – runs every story map with the unlock-all cheat (one run per map).
- `tools/labelbox.cpp` – finds the map-name label on the map screen (C++), for mapping the cursor path.
- `tools/montage.cpp` – tiles screenshots into one contact sheet (C++).
- `tools/png_crop.cpp` – crops and enlarges a screenshot region for side-by-side checks (C++).
- `scripts/*.txt` – drive scripts (`god5.txt` is the full route to the god view).

## Reference video (added 2026-12-18)

The user found a recording of the PC version's intro and Map 1 opening:
https://www.youtube.com/watch?v=diTXPAzUX94 (2:20, 576x360). Useful timestamps:

| Time | Scene | ReXGlue | Main |
|---|---|---|---|
| 0:05-0:45 | golden intro cinematic (mask, gate) | plays | plays; one frame of it later stays stuck on screen |
| 1:12 | rock island in a stormy sea, night | rock right, **sea missing** (flat dark plane) | - |
| 1:25 | "Hold LT to create the Breath": dark sea in front, sandy shore at the horizon, dark blue clouds | figures, sky, colours right; **sea and sand missing** | sea surface with waves present; sky orange-brown (the stuck cinematic frame) and the right-edge band |
| 1:40 | tribe on lit sand among rocks | (not captured) | - |

So each build has the half the other lacks: ReXGlue gets everything except the sea and sand
surfaces (the simulated heightfield layers); main draws those surfaces but shows the stuck
cinematic frame and, later, the white-out. Main stores 16_16 render targets with the full
-32..32 range (CLAUDE.md, "k_16_16 targets ... resolve as signed integers with exp bias 10"),
ReXGlue clamps them to -1..1: this strengthens the 16_16 range explanation for ReXGlue's
missing terrain.

## SDK patch (2026-12-18)

The user approved patching the SDK (timeboxed to about a day). It took about 3 hours.

**Root cause of the flat terrain.** Logging every resolve from a 16-bit fixed EDRAM target
(`FROMDUST_RAW16_LOG=1`) shows exactly two kinds during title, intro and god view:

| Count | Source | Destination | Number format | Exp bias | Samples |
|---|---|---|---|---|---|
| 182 | k_16_16 | k_16_16 | signed integer | 10 | 1x |
| 18 | k_16_16_16_16 | k_16_16_16_16 | signed integer | 10 | 1x |

These are the heightfield chain from main's BLOCKERS.md item 1. A nonzero exp bias forces
ReXGlue's full (shader) resolve, and its full resolve shaders ignore `copy_dest_number`:
they pack fixed destinations as unsigned normalized values. Every height times 2^10 saturates
to 1.0 or clamps to 0, so the terrain comes out flat. (Canary fixed this in d119505, "Full
resolve can also now pack fixed destinations according to copy_dest_number"; ReXGlue ported
that commit's texture-fetch half but not its resolve half.)

**Fix.** A k_16_16 EDRAM value n stands for n * 32 / 32767. Resolved to signed integers with
exp bias 10 it becomes n * 32768 / 32767, i.e. the raw integer n. So
`ResolveRequest::GetCopyShader` (src/gpu/xenos/draw_state.cpp) now sends exactly this case
(same 16_16 or 16_16_16_16 format, signed integer, bias 10, single sample) to the fast resolve,
which copies the EDRAM bits unchanged. `FROMDUST_RAW16=0` turns it off for A/B tests.
Patch: `patches/rexglue-sdk-0.15.0-raw16.patch`.

Also applied, but **not** what fixed the terrain: the -1 to -32 EDRAM unpack clamp in the
full resolve shaders (Canary 2eea146b), done on the shipped DXBC by `tools/patch_resolve_clamp.cpp`
(C++; rewrites the immediates and recomputes the DXBC checksum, verifying the stored checksum
first). With only this change the terrain stayed flat (run clamp1).

**Building it.** `tools/build_sdk.ps1` applies the patch to the SDK source
(`_Tools/rexglue-sdk-src`, tag v0.15.0, local branch `fromdust-16_16-range`, commit 7f3c6ef,
not pushed), patches the shaders, builds only the D3D12 backend
(`rexgpu-xenos-d3d12.dll`, a few minutes) with **LLVM 22.1.8** (`_Tools/llvm-22.1.8`, official
release trimmed to the compiler, 0.9 GB; ReXGlue refuses Clang < 22 on Windows), and writes
`_Tools/rexglue-sdk-0.15.0-fromdust` = the prebuilt SDK with that one DLL replaced.
`build.ps1` uses that SDK when it exists. Everything else stays the prebuilt v0.15.0.

**Result** (run final2, clean build against the patched SDK, fresh profile):
- 0:40 into Map 1: "Bereft of memory and without a breath of this unknown land" over the rock
  island in a stormy, foaming sea: matches the reference video at 1:12.
- "Hold LT to create the Breath": dark sea in front, sandy shore and a dune on the horizon.
- God view: sand bank, jagged rock ridges, the sea channel, the tribe and the red path,
  matching Canary's screenshot of the same tutorial step.
- Vulkan is not patched (its resolve shaders are SPIR-V); D3D12 is the default.

## Fixed: "storage device contains a file that is corrupted" at the title (2026-12-18)

**Symptom.** After START, in about one boot in three with a saved profile, the title showed
"The selected storage device contains a file that is corrupted or impossible to open". The
same profile file then loaded fine on the next boot.

**Not the data.** A rejected profile (`runs/final2/previous-profile`) and an accepted one
unpack to the same 2,992 bytes except two timestamps; both are valid zlib streams with
correct Adler-32 (checked with the real zlib, `tools/profile_inflate_check.cpp`, and
`tools/profile_dump.cpp`). Of five boots with the rejected file, two showed the error and three the
autosave notice, and in the failing boots the game never called its own `inflate`
(`sub_825C9B40`, zlib 1.2.3). So the game gave up before it looked at the data.

**Root cause: a race between two game threads.** The profile save manager keeps a state per
user at `manager + 384 * (user + 5)`: 0 not loaded, 1 loading, 2 loaded, 3 failed.
- Thread A loads the profile (`sub_82599A30`: one `XamUserReadProfileSettings` call for the
  size, one for the data; state 1 while it runs, 2 when done).
- Thread B, the save file loader (`sub_825772F8`, a virtual method), asks the manager for the
  data through `sub_8257EE50` (vtable +52). That method copies the data out when the state is 2,
  queues a load when it is 0 or 3, and **returns 0 (refused) when it is 1**. The loader turns a
  refusal into error 21, which the title reports as a corrupted file.

Logged in a failing boot: `profile read size query` -> `file load start` -> `file load result 21`
-> `profile read data` -> `state 2`. Thread B got in between thread A's two calls. On the
console thread A finishes first; on a PC it loses the race regularly.

**Fix (title hook, no SDK change).** `src/fromdust_hooks.cpp` hooks `sub_8257EE50`: while the
user's state is 1 it waits (2 ms steps, at most 5 s) for the running load to finish, then runs
the original method. The game then takes the normal "loaded" path.
`FROMDUST_SAVE_LOG=<file>` logs each request (state, wait) and each save file load result.

**Verified.**
- The rejected profile, 7 boots with the fix: 7 x autosave notice, never the error. Two of
  them hit the race (waited 2 ms) and loaded normally (runs fix1-fix7).
- Save cycle: fresh profile -> god5 play run (cyc_play; first request finds no save, result 22,
  the new-player path; the game writes the profile and reads it back, result 0) -> reboot with
  that profile (cyc_cont; hit the race, waited 2 ms, loaded, result 0) -> menu -> Play ->
  New story starts Map 1 normally.
- Verified 2026-12-18: "Resume the story". The user played Maps 1 and 2 by hand into Map 3
  with no problems reported (1280x720 window). After a reboot with that profile
  (run cont3, FROMDUST_KEEP_PROFILE=1): the race was hit again (waited 2 ms), the load result
  was 0, Play offered "Resume the story", and the map screen showed three maps unlocked with
  "The roar of the sea" (Map 3) selected. The saved blob unpacks cleanly (2992 bytes, Adler-32
  OK, strict zlib OK). The game keeps its whole save in the title profile settings
  (0x63E83FFF/FFE/FFD); no content package is used.
- The earlier "trial profile blob" note (What was needed) was the same race, not the trial.

`run.ps1` still starts each run from a fresh profile so runs are comparable; set
`FROMDUST_KEEP_PROFILE=1` to keep the current one.

## Resolution scale (2026-12-18)

ReXGlue's own draw resolution scale works on From Dust with the patched SDK. Same route
(`scripts/god5.txt`, 960x540 window, fresh profile) at three scales:

```powershell
./run.ps1 scale1 scripts/god5.txt
./run.ps1 scale2 scripts/god5.txt --gpu.resolution_scale_x=2 --gpu.resolution_scale_y=2
./run.ps1 scale3 scripts/god5.txt --gpu.resolution_scale_x=3 --gpu.resolution_scale_y=3
```

- All three reach the same god-view scene at the same script times; title, menus, the Map 1
  intro and the tutorial look the same apart from sharpness.
- No "reducing to NxN" warning in the log at 2x or 3x, so the requested scale was used
  (warnings are logged; the window title does not show the scale).
- 4x crops (`tools/png_crop.cpp`, `runs/scale*/zoom_*.png`, git-ignored) show the scale is in
  effect: at 3x the rock texture, the tribe figures, the threshold light and the sea ripples
  are clearly finer than at 1x, even after the downsample to the window.
- Terrain (the 16_16 heightfield resolves the SDK patch touches), sea and shore are intact at
  2x and 3x: no seams, holes, flat patches or offset edges.
- Not measured yet: frame rate and GPU load at each scale, scales above 3x, and a large
  window (test runs stay small). Output is downsampled into the 960x540 window, so this
  checks correctness and supersampling, not native 1440p/4K presentation.

## Frame rate (2026-12-18)

**Default is now 60 fps** (`src/main.cpp`: title-layer `gpu.vblank_rate=120`). From Dust
presents every second vblank, so ReXGlue's default 60 Hz vblanks give the console's 30 fps and
120 Hz vblanks give 60 fps. Override in the config file or on the command line:
`--gpu.vblank_rate=60` is the original 30 fps, `240` asks for 120 fps; `--gpu.vsync=false`
switches to 1 kHz vblanks (unlocked).

Measured with `FROMDUST_FPS_LOG=<file>` (`src/main.cpp`; once a second, ReXGlue's own count of
new title frames). Evidence in `runs/framerate` (git-ignored). RTX 3070 laptop, 960x540 window:

| Setting | God view (Map 1) |
| --- | --- |
| default vblanks (60 Hz) | 30.0 fps, flat |
| `vblank_rate=120`, 1x | 58 average: 60 half the time, 55-59 most of the rest, dips to 52 |
| `vblank_rate=240` (120 target), 1x | menus 98-120; god view 83 average (78-87); same earth test result as 30 fps |
| `vblank_rate=120`, 2x | 59 average, dips to 52 |
| `vblank_rate=120`, 3x | 30 average (27-31): GPU-bound, vsync drops to the next step |
| `vsync=false` (unlocked) | 30-195 fps, mostly 40-80 in the god view; uneven |

**Water, lava and sand ran too fast above 30 fps until 2026-12-20.** The 2026-12-18 test (absorb
and release earth on Map 1) missed it. The engine's clock is real time, but these parts count frames.
Each now runs 30 times per second of game time:

| Part | Above 30 fps before | Fix |
| --- | --- | --- |
| Terrain simulator: one fixed step per frame | 117 steps/s at 120 fps | `sub_823114A8`, `src/fromdust_hooks.cpp` |
| Flow streaks and smoothed flow map on water and lava | up to 4x at 120 fps | passes of `sub_8214F888`, same file |
| Springs and sea-edge drains: fixed amount per frame, fade-in in frames; also the scripted source | 4x the matter at 120 fps | `sub_8A0D4DA8`, `sub_8A0A7D20`, `src/fromdust_sources.cpp` |
| Nature sounds: levels move a fixed part per frame | up to 4x faster fades | `sub_8A1BEC88`, `src/fromdust_ambience.cpp` |

With the simulator at 30 steps per second the god view shook above 30 fps when the water under the
cursor rose or fell; `src/fromdust_camera.cpp` moves those heights smoothly between steps.

Checked against 30 fps in the same build:
- Simulator: 30 steps/s at 30, 60 and 120 fps, also behind the pause menu; 120.0 fps held on Map 1.
- Map 5, whole runs at one rate: water change per step -4.3 to -0.5 at 30 and at 120 fps (without the
  source fix it grew by up to 70 at 120 fps). Height path under the cursor 0.037/s and 0.040/s.
- Sea: water movement within about 8% on Maps 1 and 3 (30, 60, 120 fps).
- Edits on Maps 3, 9, 10 and 11: no place gets a larger dose per second at high fps, apart from lava
  vents that erupt on their own schedule (same dose, at most 30 per second).
- Picture motion (`tools/motion.cpp`), high fps against 30, before the source fix: Maps 1, 3, 5, 9, 10
  and 11 between 0.95 and 1.07 (Map 10 was 2.00 without any fix).
- Absorb and release: same ball, fall and mound at 30, 60 and 120 fps.
- Earthquake shake runs on real time; its short cycle is rounded to whole frames (0.100 s at 30 fps,
  about 0.083 s at 60 and 120). Left as it is.

Not verified: fast-forwarded cinematics with the limits, the camera's smoothed ground clamp (never
active in the tests), the sound fades by ear, long play sessions.

Test tools: `tools/grid.cpp` (simulator cells per rate), `tools/motion.cpp` (picture motion per rate),
`tools/ratescan.cpp` (memory that changes per frame), `tools/watch.cpp` (who writes an address).
Variables: `FROMDUST_FPS_FILE` (target re-read while running), `FROMDUST_SIM_LOG`, `FROMDUST_VIEW_LOG`;
to switch a fix off: `FROMDUST_SIM_PER_FRAME=1`, `FROMDUST_SOURCES_PER_FRAME=1`, `FROMDUST_CAMERA_RAW=1`.

Engine clock (default module): frame time 0x82640744, game time 0x82640730, last real time 0x82640734,
fixed step override 0x8264074C. An earlier version of this page gave wrong addresses.

Note for the legacy build: its 60 fps unlock and "game speed does not change" comment were
copied from the Lollipop Chainsaw runtime on 2026-12-02 and never checked on From Dust; its
front-end 30 fps cap (`noteFrontEndFrame`) is never called.

## Profile and simulator speed-up (2026-12-18)

Tool: `tools/sampler.cpp` (C++, DbgHelp): attaches to the running game, samples every thread
that ran since the last pass, walks its stack and reports per-thread CPU and hot functions.
Symbols: `./build.ps1 -Config RelWithDebInfo`, then `FROMDUST_BUILD=RelWithDebInfo ./run.ps1 ...`.
At 1000 passes a second the sampler slows the game (only about 53 passes a second got through,
and the game dropped to 30 fps); at 2 a second it only reads thread CPU times. Reports are in
`runs/framerate/profile` (git-ignored).

**Where the time goes (god view, Map 1):**
- Three worker threads in `GalileoSimulatorWater_9_9` (guest threads F80010B8/BC/C0) run the
  terrain/water step. Hot functions: `sub_89199A98`, `sub_89190000`, `sub_8919FA08`, nearly
  all VMX128 vector code (translated to SIMDe/SSE).
- The main game thread spends about 85% of its samples waiting inside
  `GalileoSimulatorWater!sub_88518840` for that step to finish, every frame.
- The GPU command thread is 10-50% busy, so it is not the limit; 1x and 2x run at the same rate.
- The step runs once per frame, scaled by the elapsed time (which is why game speed is right
  at any frame rate): worker CPU was 33% at 30 fps, 65% at 60, 78% at 74 (120 target), about
  10.5 ms per worker per frame. That step capped the frame rate in the 70s-80s.

**Fix: guest registers in C++ locals for the two simulator modules** (`fromdust_manifest.toml`:
`ctr_as_local`, `xer_as_local`, `reserved_as_local`, `cr_as_local`, `non_argument_as_local`,
`non_volatile_as_local` on GalileoSimulatorWater and GalileoSimulatorWater_9_9). Codegen
reported no function that reads a non-volatile register before writing it, so no
`share_registers` entries were needed. Only these two DLLs rebuild (14 s).

| Build | 120 target, god view | 60 target, god view |
| --- | --- | --- |
| before | 74 average (70-80) | 58 average, dips to 52 |
| registers in locals | **96 average (85-103)** | **60.0 for 30 of 30 s** |
| + AVX2 for the two modules | **109 average (103-113)** | not measured |

The simulation result is unchanged in both: the 2 s absorb and the release/flow sequence end in
the same pile as the 30 fps reference (`locals_r5.png`, `avx2_r5.png`).

AVX2 is on by default since 2026-12-18 (`FROMDUST_SIM_AVX2` in CMakeLists.txt): `-mavx2` only, no
FMA, so float results cannot change. The game needs an AVX2 CPU (Intel Haswell 2013 / AMD
Excavator 2015 and newer, Steam Deck included); `src/main.cpp` checks before the simulator DLLs
load and shows a message instead of crashing. `-DFROMDUST_SIM_AVX2=OFF` builds for older CPUs.
Default build re-measured: 60.0 average at the default 60 (one 59 second in 30), 113 average
(108-118) at the 120 target; earth test still matches 30 fps.

**All modules (later on 2026-12-18).** The flags moved to the shared layer of the manifest, so
all 7 images use them. Codegen then reported 14 functions (13 in Default.xex, 1 in
GalileoTexture) that read non-volatile registers their caller set; they have
`share_registers = true` under `[functions]`. Result: 120 target 114 average (109-118; was 113),
default 60 flat, earth test unchanged, maps 9 and 13 load and hold 60. The gain is small because
the game is near its 120 cap; it is headroom for slower CPUs.

Earlier note: Not done yet: the same register flags for the main module and the other DLLs (the main thread
and the GPU thread are the next costs once the step is faster), a longer play test of the
regenerated simulator in later maps.

## Cheat: unlock all levels, and every map tested (2026-12-18)

`--fromdust.unlock_all_levels=true` (or `unlock_all_levels = true` under `[fromdust]` in the
config file) unlocks all 13 story maps and all 30 challenges.

**How it works.** The save is the title profile setting 0x63E83FFF: a 20-byte header and zlib
data that unpacks to 2992 bytes (`tools/profile_dump.cpp` unpacks and compares blobs). Comparing
the Map 1 and Map 3 saves showed record blocks `[0x28, 0x12345678, 0x1C, 0x12345678, flag, ...]`:
13 story-map records with the unlock flag at 0x78 + 0x28 * map, and 30 challenge records with
it at 0x290 + 0x28 * challenge (a Map 3 save has 3 and 8 set). `src/fromdust_hooks.cpp` hooks
the game's zlib inflate (`sub_825C9B40`). After the game unpacks a save, the hook checks the header
and all 43 record headers, then sets the flags. Nothing changes if the layout does not match. The
game writes the unlocks back at its next autosave, so they stay in that profile. Without a
save (first start) there is nothing to unlock yet. `FROMDUST_SAVE_LOG` logs each use.

**Verified** (`tools/levels.ps1`: one run per map from the Map 3 save backup; the cursor path
on the map screen is right x5 = maps 2-6, down = 7, left x6 = 8-13; sheets and fps logs in
`runs/levels`, git-ignored):

| Map | Name | Result |
| --- | --- | --- |
| 1 | The breath | plays (saved state) |
| 2 | The ritual | plays, vegetation grows over the island |
| 3 | The roar of the sea | plays, tsunami warning |
| 4 | The first power | plays, river flows, tsunami timer |
| 5 | The thousand sources | plays, springs and river |
| 6 | Wildfires | plays, fire and water trees |
| 7 | Waves | plays |
| 8 | High tides | plays, powers wheel |
| 9 | The tears of stone | plays, lava rivers and eruptions |
| 10 | The raging earth | plays, lava flows |
| 11 | Emergence | plays, volcano |
| 12 | Movements | plays, rain and rising water |
| 13 | Origins | plays (dark storm opening) |

- Every map loads, renders correctly and holds 60 fps in play (the menus run at 30 as always).
  Each run absorbs and releases earth and moves the camera; the maps were not played to the end.
- Challenges: without the cheat pages 3-5 of Challenge mode say "You can unlock this challenge
  by playing story mode"; with it every page lists a challenge. "Wagons of Fire" (page 5)
  loads and plays at 60 fps.
- The map 9 run failed once (a menu press was lost and the cursor taps moved in the main
  menu); it passed when run again.

## Options added (2026-12-18)

- `fromdust.fps` (default 60, 30-240): sets `gpu.vblank_rate` to twice the value at the title
  layer through a `Bind`, so it also applies when changed at run time, and an explicit
  `gpu.vblank_rate` still wins. Measured in the god view: 30 -> 30.4, 120 -> 112.8.
- `fromdust.skip_intro_videos` (default on): hooks BinkOpen (`sub_82607B60`, called only from the
  video wrapper `sub_822A7380`, found from Bink's "Not a Bink file." string in `sub_82606290`). The
  boot plays two videos before the title (Ubisoft logo 179 frames, Dolby 119, both 1280x720);
  each gets frame count 1 (HBINK + 8) right after it opens. Making the open fail instead left the
  boot on a black screen. Only the first two videos and only before the first save request (title)
  are touched. Title after about 11 s instead of 20; a fresh-profile run into Map 1 still works.
  The ESRB and Bink screens are not videos and still show.
- `gpu.anisotropic_override` = 5 (16x) at the title layer; same 60 fps at 2x resolution, no visible
  change in the dark Map 1 scene.
- FXAA (`gpu.xenos.swap_post_effect=fxaa`, SDK) checked: renders correctly, 60 fps.
- Mouse cursor hides after 2 s idle (`ui.cursor_timeout` = 2 at the title layer). The F4 settings
  overlay (SDK) lists the `fromdust` options, so the frame rate can be changed in game.
- Ultrawide: first tried a 21:9 video mode (`ui.video_mode_width=1680`, `present_aspect=21:9`),
  which only stretches the 16:9 image. Done properly on 2026-12-19, see below.

## Straight to the title, skip and fast forward cinematics (2026-12-19)

- `fromdust.skip_intro` (default on; replaces `skip_intro_videos`): the two logo videos get frame
  count 1 as before, and the rating and Bink screens, which are timed pictures, pass because the
  guest clock runs 16x (`rex::Clock::SetGuestTimeScalar`) from launch until the title asks for the
  save, 1.5 s after the second logo video opened, or 30 s at most. The scalar moves the game timers,
  the vblank and its frame time together. Title after about 2 s (shots every 0.5 s: rating screen
  for about 1 s, then the title); the save loads normally and a new game reaches Map 1.
- `fromdust.skip_cinematics` (default off): every video after the title gets frame count 1. Map 1
  opens with a 640x368, 150-frame video; with the option, play starts at once.
- Fast forward: hold `fromdust.fast_forward_key` (default F6, an SDL key name, read with
  `SDL_GetKeyboardState` while the window has focus) or `fromdust.fast_forward_button` (LS, RS or
  Back, default off, pad 1) and the guest clock runs at `fromdust.fast_forward_speed` (default 4x,
  1-16). Works for the in-engine cinematics, which are scripted on game time (the migration to
  the next map, the map title card and narration): Map 3 title card to play in about 3 s instead
  of about 12. It speeds up play too. The real speed is capped by the host: the title at 4x shows
  about 175 fps instead of 60.
- SDL3 is linked to the exe for the key read (the SDK ships `SDL3.lib` and stages the DLL).


## Ultrawide (2026-12-19)

`fromdust.aspect_ratio` (W:H such as `21:9` or `32:9`; empty = original 16:9). The 3D view widens
(Hor+: same vertical view, more at the sides), the HUD and menus stay 16:9 in the middle, and
videos are shown at 16:9 with side bars. Tested at 21:9 (1260x540 window) and 32:9 (1920x540): title,
menu, map screen, Map 1 opening video and Map 1/Map 3 god view; 60 fps at 21:9 like at 16:9.

How it was found:
- The `K3D_ScreenRatio` config (display object `[0x82638B58] + 4`, enum: 1 = 4:3, 2 = 2.4, 3 = 16:9,
  4 = 16:10, table in `sub_82105410`) is not what the 3D camera uses: forcing it changes nothing.
  Patching the float candidates for 1024/600 in memory did nothing either.
- A memory scan for perspective matrices in the god view found them with m11 / m00 = 1.7067 =
  1024 / 600: the projection takes its aspect from the render size (`[0x82638B58] + 0x2C / + 0x30`).
- A write watch (guest page read-only, vectored exception handler, host RIP mapped with a linker
  map) on one of them led to `sub_8215C458` (copies the view's matrices into shader constants), and a
  second watch on its source (`[0x826387DC] + 0x90`) to `sub_8210B038(view, projection, ...)`, which
  copies a finished projection into a view. Both experiments were removed after use.

The hook on `sub_8210B038` (src/fromdust_hooks.cpp), before the copy:
- a perspective matrix (m23 = +-1, m33 = 0) whose m11 / m00 is the render aspect gets
  m00 = m11 / target (and m20 scaled the same); shadow and other projections have another aspect;
- the Flash UI's orthographic 1280x720 matrix (m00 = 2/1280, m11 = -2/720, from the caller at
  0x82171018) gets m00 and m30 times (16/9) / target, so the HUD, menus and subtitles keep their
  shape in a centered 16:9 area.
The 1024x600 image is then presented at the target aspect (`gpu.xenos.present_aspect`, set from the
clock thread in src/main.cpp). Bink videos are drawn to the whole frame without these matrices, so
while one is open (BinkOpen `sub_82607B60` / BinkClose `sub_826083E8` hooks count them) the
presentation switches to 16:9.

Notes: the 1024 render width is spread over the wider screen; `gpu.resolution_scale_x` higher than
`_y` gives back horizontal detail: 3 x 2 at 21:9 works but runs at about 41 fps in the god view on the
RTX 3070 laptop (2 x 2 holds 60); one 3 x 2 run lost a key press at the title. No culling at the new edges was seen in
the tested scenes.

## Recommendation (revised 2026-12-18): switch to ReXGlue

With the terrain fixed, ReXGlue matches the reference video on every scene checked (title,
intro cinematic, Map 1 intro, Breath sequence, god-view tutorial), while main still has the
title artifacts, the stuck cinematic frame, the right-edge band and the white-out. The SDK
patch is one small, isolated change plus a reproducible build script.

Next steps in order:
1. ~~Fix the profile/"corrupted file" issue~~ done (title hook); "Resume the story" verified.
2. ~~Play past the tutorial~~ done: the user played Maps 1-2 into Map 3 by hand, all working.
   Continue further (Map 3 onward) by hand as time allows.
3. Port the release model (players compile from their own game files on first launch) and
   Recomp options from main.
4. Offer the raw-16_16 fix upstream (rexglue/rexglue-sdk) once it is generalised (proper
   copy_dest_number packing in the full resolve), only with the user's approval.

## Aspect ratio follows the window (2026-12-19)

`fromdust.aspect_ratio` now defaults to `auto`: the window's pixel size (SDL, reduced by its
GCD) sets both the projection hook's target and `gpu.xenos.present_aspect`. `W:H` still fixes it;
`original` (or any other text) keeps the game's own projection.

- **16:9.** The game builds its projection from the 1024x600 render target (aspect 1.7067) and the
  image is presented at 16:9, so the original view is 4% stretched. `auto` widens it to 16:9;
  the HUD is untouched (`runs/cmp169.png`, original left).
- **Narrower than the render target (16:10, 4:3).** Vert+: m11 (and m21) shrink to `m00 * target`,
  so the width is kept and more height shows. The Flash UI ortho is fitted to a centered 16:9
  band the same way (m11 and m31 scaled by target / (16/9)).
- **Wider.** Hor+ as before.
- Videos still present at 16:9 while one is open.

Checked at 960x540, 1280x800 and 1260x540 windows: title, menu and Map 1 god view correct,
60 fps throughout.

## Keyboard and mouse by default; frame rate headroom (2026-12-19)

**Controls.** The SDK's keyboard and mouse gamepad (`hid.mnk_mode`) was off by default, so only
the test runner could play without a controller. `src/main.cpp` now turns it on at the title
layer with a layout taken from the game's own controls screen (Help & Options > Controls):
left/right mouse = LT absorb / RT release, Q = LB, E = RB, Shift = X, 1-4 = D pad, WASD and the
arrows keep the SDK defaults (cursor and camera). README lists the table. Checked in the Map 1
god view: the left button takes sand, the right drops it, D and Shift+A move the cursor, E
enters and leaves the global view. `tools/drive.cpp` gained `lmb` / `rmb`.

**Frame rate.** God view, same save and script, default 1x resolution:
- 120 target: holds 120 (one dip to 86 while loading).
- 144 target: about 143.
- 240 target (uncapped): 157 average. The sampler (2 passes/s) shows the GPU command thread at
  81% and the main thread at 78% of a core, the three simulator workers near 48%: no single hot
  spot left.
- `forward_stack_stores` on all modules: 156 vs 157, no gain, not kept.

## The mouse moves the Breath (2026-12-19)

`fromdust.mouse_cursor` (on) and `fromdust.mouse_sensitivity` (1.0), in `src/fromdust_mouse.cpp`.

**Finding the cursor.**
- Float diffing of the whole guest memory only found render copies (cursor vertex buffers in
  physical memory, dust particles at 0x415Bxxxx).
- The script natives (`IO_JoystickStickGet`, `CAM_View2Dto3D`...) are never called: dustai is
  compiled script and calls the engine directly. The engine's stick read is `sub_82592D10(pad,
  stick, out)`; dustai reads the left stick from 0x8A1FA5F8 into its pad object.
- A marker stick value from that hook plus a memory scan found the pad object; a page-protection
  read watch (VEH + single step, host RIP mapped back through the function tables) found the
  reader `sub_8A1F4298`, the cursor update. It moves `[0x8A295318] + 1744` (x, y, z; z up) by the
  stick-driven vector and keeps it on the map.
- Main 3D view: `sub_8210B038` gets the view object in r3; after the copy, +272 is the view matrix
  and +144 the projection (row vectors; +464 is their product).

**Design.** An absolute pointer does not work: the camera keeps re-centring on the cursor, so a
still pointer off-centre drags cursor and camera along without end. Instead the pointer is locked
in the god view and the hook moves the cursor's screen position by the mouse motion, casts it
back onto the plane at the cursor's height and writes the position. With the stick centred the
game treats the cursor as idle and pulls it back to the nearest point of interest (the totem),
so while the mouse moves the stick reads a small push (0.3) in the motion's direction; when the
mouse stops the cursor settles like with a controller. Stick or WASD over 0.25 takes control back.

**Checked** (`FROMDUST_MOUSE_LOG`): each motion step lands the cursor where the projected target
was (screen error under 0.005 NDC plus the small push), left/right/forward/back on Map 1,
camera follows, pointer free in menus.

## Recomp Settings menu (2026-12-19)

**F1 overlay** (`src/fromdust_menu.cpp`): an ImGui overlay added with `IUISystem::AddOverlays`
from `OnInit` (hotkey setting `ui.bind.recomp`). It edits settings by name through the settings
registry at the runtime layer and calls `rex::app::SaveSettings()` once no widget is active.
Notes:
- `OnShow` runs without a current ImGui context (GetIO crashed); the IO is set up on the first
  `Draw`.
- With ImGui keyboard navigation on, ImGui takes every key while the overlay shows, so the SDK's hotkey
  never sees the second F1; the overlay closes itself on F1.
- While an exclusive overlay shows, the SDK zeroes the pads for everyone (`GetState`), so the menu
  reads the controller through SDL3 gamepads itself and feeds ImGui's gamepad keys. Untested
  with a real controller (the test driver can only send keyboard and mouse).

**In-game entry** (`src/fromdust_menu_entry.cpp`). The menus are Flash; all their text comes
from `sub_8230EB58(text reference)` (Default.xex), which returns the UTF-16BE string of the
current language. The first word of the reference is a language-independent key:
`A9204E7C` = "Leaderboards" (main and pause menu), `0780153F` = "You need to be signed into Xbox
LIVE to access this functionality." (shown when Leaderboards is chosen). The hook returns its own
"Recomp Settings" from the guest system heap for the entry. Game data and loaded text stay untouched.

**In-game pages** (`src/fromdust_menu_page.cpp`, settings table shared with the overlay in
`src/fromdust_menu_items.h`). The entry opens the game's side panel (as Help & Options) with the
categories, and a category opens the game's Settings page with our rows. The menus live in the dustai
module, which is its own DLL target: its functions can be hooked with `REX_HOOK_RAW` from a source
added to `fromdust_dustai_x360_f` with `target_sources`. Notes:
- The menu object is a state machine (`sub_8A0609A0`, one input handler per state). The hooks replace
  the LIVE popup builder (`sub_8A0572E0`, told apart by return address) and take over the input
  handlers of the side panel (`sub_8A05B598`) and the Settings page (`sub_8A05B738`) while our page
  is the one showing.
- The Flash page has five rows; longer lists scroll. Rows 1-4 always have a check mark, also when
  empty, and row 5 has none, so every row shows its value as text and every page has four rows or more.
- Setting a row's text resets its highlight, and selecting it again only works once the movie has
  advanced, so the selection is sent 80 ms later.
- Changes are posted to the UI thread; the file is saved 700 ms after the last change and on closing.

How it was found: memory scan for the UTF-16 text, page-guard watch on the record (only the
script's wcslen/wcscpy read it), then a scan for pointers to the record and a watch on those,
which caught `sub_8230EB58` reading the text table. The sign-in checks (`sub_8257F690`, around
XamUserGetSigninState) run only at boot, so they were no use as a trigger.

Checked in the main menu and in the pause menu on Map 1 (keyboard through the pad mapping): opening,
scrolling, changing values with A and left/right, going back level by level, the config file, resuming
the game; the game's own Help & Options and Settings pages still work; F1 opens and closes the overlay.
Not checked: a real controller, and the "(after restart)" note.

## Cheats page: last level powers, no cooldown, instant pickup (2026-12-20)

`src/fromdust_cheats.cpp` (dustai module), settings `fromdust.all_powers`, `no_power_cooldown` and
`instant_pickup`, category "Cheats" in `src/fromdust_menu_items.h`. "Unlock all levels" moved there; the
Game page got the fast forward button instead, as every page needs four rows.

**Powers.** The power manager (`[8A28269C]+80`, update `sub_8A210E78`) has four D pad slots. Powers 14 to
17 are the last map's creation powers (earth, lava, water, plants; names in text table 6).
- The cheat writes them into the slots with no village and sets bit 2 of +1580, the game's own
  "NoCooldownMode". `sub_8A20D330`, with which villages fill the slots, is held back meanwhile.
- They only act on the last map (`sub_8A2305C8`), so that question is answered yes for the manager and the
  cursor only; asked by anything else (totems, ambience, boundaries) it keeps the real answer.
- The limits on what can be made (+1384, counts at +1460) are lifted around `sub_8A20DF48`.
- The save writer `sub_8A20BC90` sees empty slots and no bit 2.
- The icons read the village of each slot. Without one `sub_8A159D80` read address 0x200 and crashed, so
  the cheat draws the icons itself and the village badges are skipped.

**Instant pickup.** `sub_8A191FC0` takes matter cell by cell within a circle. Raising the rate alone took
about 130 of 1100 units, as that is all the loose sand in the circle. The hook repeats the step with
an even layer each time, in a circle growing up to 4 times. What the Breath holds (+1544) is cleared at the end
of the first step and normally set by the second, which never comes here; the hook sets it, otherwise
the ball is invisible and has no kind. Trees: the time in the template (+420, +316) is taken as 0 (not tried in the game, nor was lava).

**Also fixed:** after a visit to Recomp Settings the next pause opened the empty Leaderboards page once. The
menu's "state after a popup" (+48) had been left on Leaderboards.

Saves: the profile is `user/58410A91/profile`, but each map's progress is in
`user/B13EBABEBABEBABE/58410A91/00000001/DUST/MAP_xx.SAV`. Test with `--app.user_root=<other folder>`.

## Exit game closes the program (2026-12-20)

"Exit game" in the main menu asks "Are you sure you want to quit the game?" on the game's own page. After
Yes the SDK's `TitleApp::OnTitleExit` showed a second box ("Title exited", Restart / Exit) that needed a
mouse. `FromdustApp::OnTitleExit` (`src/main.cpp`) now shuts the program down for a normal exit; the box
stays for errors (bug check, unreadable title data). Checked: back, Yes from the main menu, and Yes after
playing Map 3 and leaving it through the pause menu (which asks its own question and returns to the map
screen). Both closed at once, with nothing in the log or the Windows event log. Keyboard only.

## Save slots, backups, remapping, 5.1 (2026-12-20)

**Saves** (`src/fromdust_saves.h/.cpp`). The save is `58410A91/profile` plus `B13EBABEBABEBABE/58410A91`, and
both always move together. The active slot stays where the game looks; the others are in `slots/<n>`. Moving and
restoring happen in `OnTitleLaunch`, before the title opens a file, and after a backup. `slots/active.txt` names
both slots during a change, so a change that was cut short is finished at the next start. A thread compares
sizes and times once a second and copies after 3 quiet seconds; a copy during which the files changed is
thrown away. Files equal to those in the last backup are hard linked. Restarts use `rex::app::RequestRestart`.

**Remapping** (`src/fromdust_remap.cpp`). Keys are the SDK's `hid.keybind_*`, read with its `IKeyCapture`
(Shift, Ctrl and Alt on their own are added here). The SDK has no remap for controllers and merges the keyboard into the
pad state, so buttons are remapped below it, in SDL's mapping of the controller. The menus (one is in another DLL) start a
capture through the setting `fromdust.capture`. `FROMDUST_TEST_PAD=<file>` adds a virtual controller that holds the
buttons named in the file.

**5.1** (`src/fromdust_audio.cpp`). The game always submits six channels (FL FR C LFE RL RR, 256 samples each).
`FROMDUST_AUDIO_LOG=<file>` writes the level of each: on Map 5 the center and rear carry sound of their own and the
LFE stays at 0 in play. The SDK opens 5.1 when the device has it. Added: the low end of the five channels (two
12 dB/octave low passes at 90 Hz) goes to the LFE, at 0.3 as devices play that channel 10 dB louder.

**Menu.** The Flash side panel has only four rows, so the categories scroll, with "..." at the end that goes on.

**SDK freeze fixed** (`patches/rexglue-sdk-0.15.0-input-deadlock.patch`). The game could stop for good when F1 was
closed. The game thread polls the pads under the input system's lock, and the SDL driver waited there for the UI
thread to pump events; `ReleaseUIBlock`, called on the UI thread when an overlay closes, waits for the same lock.
The driver now posts the pump instead of waiting. Not specific to From Dust.

Checked (keyboard and virtual controller, separate user folder): slot 1 to 2 and back, byte for byte the same; a
change cut short half way; a backup after "Save game" on Map 3; restoring the older one from the pause menu;
thinning of 89 backups; remapping, swapping, canceling and resetting in both menus, with a remapped button working at
once; 5.1 with SDL's dummy device (six channels) and stereo; F1 opened and closed 60 times.
Not checked: a real controller, and real 5.1 speakers.

## Graphics options (2026-12-20)

**Camera** (`src/fromdust_camera.cpp`): scales the distances and angles of the god view behaviour in `sub_8A1FF3B0`.

**Shadows** (`src/fromdust_shadows.cpp`). The sun shadow is an atlas of four 512x512 cascades. `sub_82168D20`
(constructor, type 3) sets its size, `sub_82168C10` and `sub_821689F0` the filter texture. `sub_8210DAC8` loads
the render settings (f_MaxShadowDist at +0x42C). In Default.exe Ghidra shows code at 0x8210xxxx to 0x8216xxxx
0x3000 higher than codegen. Draw distance: raising the culling distances ten times and forcing the best plant detail
changed nothing that can be seen. The far land is hidden by fog and by depth of field, which
`sub_821C63C0` (option ENABLE_DOF at +72) now can leave out.

**SDK** (`patches/rexglue-sdk-0.15.0-graphics.patch`, D3D12 only, all `gpu.xenos.*`):

- FSR 1: `guest_output_easu.ps.hlsl` into a texture of the output size, then RCAS in `guest_output_post.ps.hlsl`.
  When the picture has enough pixels, only the sharpening runs.
- HDR: a R10G10B10A2 swap chain in ST.2084. Picture and overlays are put together in RGBA16F in guest gamma and
  converted at the end. Bright areas with strongly saturated red to yellow go up to the peak, other bright ones 15% of the way. An
  earlier, wider range made sunlit sand glare.
- Texture packs (`texture_pack.cpp`): key = XXH3 of the untiled level 0, its size and format. The guest texture is
  still loaded; the replacement only gives another view. Left out: pages the GPU wrote, and textures loaded eight times
  in quick succession. `tools/texture_pack_test.cpp` makes a pack with a grid on every texture.

God view of Map 2, RTX 3070 laptop, V-sync off, target 120, 1280x720 window. The counter counts presented frames:

| Resolution | Plain | Shadows High | FSR | FSR + HDR | Blur off |
| --- | --- | --- | --- | --- | --- |
| 1x | 5.0 ms | 7.9 ms | 5.3 ms | 5.6 ms | |
| 2x | 16.4 ms | 27.4 ms | | | 16.7 ms |
| 3x | 37.0 ms | 60.2 ms | | | |

Checked: each option on Map 2, the blur also on Map 3, a 99 texture pack at twice the size on Maps 2 and 3, both menus, FSR switched
while running. HDR was checked on an SDR display only: with white and peak at 80 nits Windows shows the same picture as
without HDR, and higher values brighten lava (Map 10) and leave sand alone (Map 5). Not checked: a real HDR display.

## Launcher, first setup, no game code in the program (2026-12-30)

`docs/LAUNCHER.md` describes how it works now; the commands above that run codegen by hand are history. Findings:

- Codegen reads the executables straight from the STFS package (`game_root` = the package), and its output is the
  same code as from the extracted files.
- The modules compiled with Zig 0.17 (clang 22, GNU ABI) work with the SDK's MSVC-ABI DLLs once two classes are
  dealt with: `IFunctionRegistrar` (its virtual destructor takes two vtable slots in the Itanium ABI, one in
  Microsoft's: the first run crashed in the registration) and `RecompiledModule` (now made by the program).
  Guest threads that stop by an SDK exception unwind through the Zig code: closing takes 0.6 to 0.75 s, as before.
- The SDK reads the name of a module's DLL in the ANSI code page, so a full path with an umlaut in it did not
  load. The modules are registered relative to the program.
- Setup time on the test laptop: 65 s for codegen in the worst case, about 2.5 minutes for compiling. Zig's first
  link builds its own C and C++ runtime for a minute on one core, so it runs beside the compiling.
