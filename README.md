# FromDust-Resurface

From Dust (Xbox Live Arcade, 2011) as a native program for Windows and Linux, made by static recompilation with the
[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk). High resolution, 60 fps and more, ultrawide, mouse and keyboard,
save slots and a settings menu inside the game.

**You need your own copy of the game** for Xbox 360 (title 58410A91). No game files, no game code and no pictures of the
game are in this repository or in a release: the first start makes them from your copy, on your PC.

## What you need

| | Windows | Linux |
| --- | --- | --- |
| System | Windows 10 or 11, 64-bit | x86-64 with glibc 2.38 or newer (Ubuntu 24.04, Debian 13, Fedora 39, SteamOS 3.7 or newer) |
| CPU | with AVX2 (Intel Haswell 2013, AMD Excavator 2015, or newer) | the same |
| Graphics | Direct3D 12 | Vulkan, with a current driver |
| Memory | 8 GB | 8 GB |
| Disk | 600 MB, and 1.5 GB more during the first setup | the same |

## Install

1. Download `FromDust-windows-x64.zip` or `FromDust-linux-x64.tar.xz` from the
   [releases](https://github.com/8bitninja64/FromDust-Resurface/releases) and unpack it into a folder of its own, not into
   Program Files.
2. Start `FromDust.exe` (Linux: `FromDust`). The From Dust Launcher opens.
3. Choose the folder that holds your copy: the Xbox 360 package (a file with a long number as its name and no extension,
   about 1.2 GB), or a folder with the extracted game.
4. The launcher makes the game's code from it: 5 to 10 minutes on most PCs, once. Nothing is downloaded, and your copy is not changed.
5. Play.

Everything stays in the program's folder (with the AppImage: `~/.local/share/FromDust`): settings in `FromDust.ini`, saves in `user`. The launcher can update the program;
your settings and saves stay.

**Windows** may warn about an unknown publisher, because the program is not signed: More info > Run anyway.
**Linux, AppImage**: instead of the archive you can take `FromDust-linux-x64.AppImage`: make it executable (file properties, or
`chmod +x`) and start it. An AppImage cannot be changed, so the first start puts the program into
`~/.local/share/FromDust` and runs it there; settings, saves and the launcher's updates are in that folder too. Keep the
AppImage as the way to start the game: a newer one updates the folder, an older one leaves it alone. To remove the game,
delete the AppImage and that folder (your saves are in its `user` folder). It needs the same system as the archive.
**Linux, archive**: unpack with `tar -xf FromDust-linux-x64.tar.xz`.
**Both**: the first setup uses the system's `tar` and `xz`,
the launcher ALSA and fontconfig (`libasound2t64 libfontconfig1` on Ubuntu and Debian); desktop systems have them.
**Steam Deck**: do the first setup in Desktop Mode, then add `FromDust` (or the AppImage) to Steam as a non-Steam game.

## Status

- The whole game runs: title, menus, cinematics and all 13 maps. Checked against the console's picture in an emulator.
- 60 fps by default with the console's game speed, water and lava included; 30 to 240 can be chosen. On an RTX 3070 laptop
  60 fps is held at the original resolution, 2x gives 54 to 60, and the 120 target 70 to 115 depending on the map.

Known limits:

- Nobody has reported a full playthrough from the first map to the end yet.
- The Linux version is experimental. It was tested with a software renderer only, which leaves holes in rocks and people; the same
  renderer on NVIDIA and Intel cards in Windows does not. Speed and AMD drivers are the open question: reports are welcome.
- Upscaling (FSR), HDR and texture packs are Windows only for now.
- Other versions of From Dust (PC, PlayStation 3) cannot be used.

## Recomp Settings menu

Choose **Recomp Settings** in the main menu or the pause menu (it takes the place of Leaderboards, which
needs Xbox LIVE). It is part of the game's own menus: pick a category ("..." means that the
list goes on), then change a value with A or left/right; B goes back. **F1** opens the same settings at any
time in a menu that looks like the launcher, with its Discord and Buy me a coffee buttons: LB/RB change the section, A selects,
B goes back, Esc, Start or F1 closes it (the hotkey is `ui.bind.recomp`). The menu always uses the controller's own buttons,
whatever actions are on them, and the game gets no input while it is open.

Both change the options while the game runs and save them to `FromDust.ini`, which the launcher changes too: frame rate, aspect ratio,
internal resolution (after a restart), antialiasing, texture filtering, V-sync, fullscreen, the graphics
options below, volume,
speakers, the mouse cursor and its speed, keys and controller buttons, vibration, intro and cinematic
skipping, fast forward speed, its controller button, save slots and backups, and the cheats.

## Graphics

Recomp Settings > **Graphics**. FSR, HDR and texture packs are in the Windows version only. The defaults are the original picture.

- **Camera distance** and **Field of view**: see more of the land in the god view. The global view (RB) stays as it is.
- **Shadow quality** (after a restart): High has twice the detail. Shadows already get sharper with the
  resolution, so High is meant for the original one: at 2x it costs about 11 ms per frame (60 to 37 fps on an
  RTX 3070 laptop).
- **Shadow distance**: how far from the camera shadows reach, from the next map on.
- **Distance blur**: off shows the far land sharp. It is the blur, not a draw distance, that hides it; plants are
  already drawn to the horizon.
- **Upscaling (FSR)**: AMD FSR 1 instead of plain stretching when the window has more pixels than the picture
  (1024x600 times the resolution scale), plus sharpening. It costs about 0.3 ms.
- **HDR** (after a restart): HDR10 on a display that is in HDR mode. The game's picture is made for SDR, so this
  build makes bright lava, fire and glow brighter, up to the peak of the display. **HDR brightness** is the
  brightness of white.
- **Texture pack** (after a restart): see below.

### Texture packs

Set `gpu.xenos.texture_dump` to `true` and play: every texture the game shows is written to `user/texture_dump`
as `<16 digits>_<size>_<format>.dds`. Make a sharper version of it at any size and save it in `user/textures`
(subfolders are fine) under a name that starts with the same 16 digits. Remember to turn the dump off.

- DDS with BC1 to BC5, BC7, RGBA8, BGRA8, RG8 or R8. Save it with mipmaps, or it flickers in the distance.
- Keep the channels as they are in the dumped file, even when its colors look swapped: the game sorts them out.
- Textures that the game makes as it runs (ground, water, shadows) and cube maps are not replaced.
- The log says how many files were found, and which ones cannot be used and why.

The dumped textures belong to the game. Do not share them.

## Save slots and backups

Recomp Settings > **Saves**:

- **Save slot**: five separate games, each with its own story progress and maps. Choose one, then
  "Switch to this slot" (A twice). The game restarts; save first when you are in a map.
- **Automatic backups** (on by default): a few seconds after the game saves, the save is copied to
  `user/backups/slot<n>/<date>-<time>` (UTC). The 10 newest stay, then one per hour (24) and one per day (30).
  Files that did not change take no extra space, so a backup is usually 2 to 3 MB.
- **Restore this backup**: choose one with left/right, then A twice. The game restarts with it. What you
  had before is backed up first, so you can go back.

Achievements and settings are shared by all slots.

## Remapping

Recomp Settings > **Keyboard** or **Controller**: press A on an action, then press the new key, mouse button
or controller button. If another action had it, the two swap. Holding Esc, or waiting 8 seconds, cancels.
The launcher (Options, Controls, **Controller buttons**) and F1 (**Controller**) show the same layout as a
picture of the controller. In the launcher two actions may also share a button: it then does both.
"Reset all" at the end of the page brings the defaults back. The sticks cannot be remapped, nor the mouse
wheel; the game's own button pictures always show the original buttons.

## Surround sound

The game mixes 5.1, and plays it when the output device of the system is set to 5.1 or more; otherwise it is mixed down to stereo.
Recomp Settings > **Audio** shows which is in use and has the levels of the center (voice), the rear speakers
and the subwoofer. The game leaves the subwoofer channel empty in play, so this build feeds it the bass
below 90 Hz of the other channels; 0% is the original mix.

## Cheats

Recomp Settings > **Cheats** (in the menus or F1). They work at once, on every level, and can be switched
on and off while playing:

- **Last level powers**: the creation powers of the last level, without villages, limits or cooldown.
  D pad (keys 1 to 4) picks one: up lava, right water, down plants, left earth. Then X (Shift) and
  B (Backspace) create with it; a short and a long press do different things. They take the place of
  your villages' powers, which come back when you switch the cheat off. Nothing of it goes into the save,
  but what you create on the map does.
- **No power cooldown**: the same for the powers your villages give.
- **Instant pickup**: earth, water, lava and trees are picked up at once. The Breath fills up in one go, and
  takes from further around when there is not enough under it.
- **Unlock all levels**: needs a restart; the game keeps the unlocks in its save.

## Options

Put these on the command line (`--fromdust.fps=120`) or in `FromDust.ini` under `[fromdust]`.

| Setting | Default | What it does |
| --- | --- | --- |
| `fromdust.fps` | `60` | Frame rate target, 30 (original) to 240. About 113 fps is reached at 120 in the god view. |
| `fromdust.skip_intro` | `true` | Boots straight to the title screen (about 2 s): no logo videos, rating or Bink screens. |
| `fromdust.skip_cinematics` | `false` | Skips every video cinematic. |
| `fromdust.fast_forward_key` | `F6` | Hold to fast forward cinematics (and play). Any SDL key name; empty turns it off. |
| `fromdust.fast_forward_button` | empty | Controller button for fast forward: `LS`, `RS` or `Back`. |
| `fromdust.fast_forward_speed` | `4` | Fast forward speed, 1 to 16. |
| `fromdust.aspect_ratio` | `auto` | `auto` follows the window: 16:9 without the original 4% stretch, wider screens (21:9, 32:9) see more at the sides, 16:10 (Steam Deck) more height; HUD and menus stay 16:9 in the middle. Or a fixed `W:H`, or `original` for the game's own view. `gpu.resolution_scale_x` above `_y` sharpens the sides (3 x 2 ran at about 41 fps on the RTX 3070 laptop). |
| `fromdust.camera_distance` | `1` | God view camera distance, 0.5 to 3. |
| `fromdust.field_of_view` | `1` | God view width, 0.6 to 2. |
| `fromdust.shadow_resolution` | `512` | Shadow map size, 256 to 1024 (after a restart). |
| `fromdust.shadow_distance` | `1` | Shadow reach, 0.5 to 3 (from the next map on). |
| `fromdust.distance_blur` | `true` | The game's blur of far land. |
| `gpu.xenos.present_fsr` / `_sharpness` | `false` / `0.8` | FSR 1 upscaling and its sharpening, 0 to 1. |
| `gpu.xenos.present_hdr` | `off` | `auto` uses HDR when the display is in HDR mode, `on` always (after a restart). |
| `gpu.xenos.present_hdr_paper_white` / `_peak` | `200` / `0` | Brightness of white and of the highlights in nits; peak 0 asks the display. |
| `gpu.xenos.texture_pack` / `_root` | `true` / `user/textures` | Replacement textures (after a restart). |
| `gpu.xenos.texture_dump` / `_root` | `false` / `user/texture_dump` | Writes the game's textures (after a restart). |
| `fromdust.unlock_all_levels` | `false` | Cheat: unlocks all 13 story maps and 30 challenges. The game saves the unlocks. |
| `fromdust.all_powers` | `false` | Cheat: the last level's four powers on every level, see Cheats. |
| `fromdust.no_power_cooldown` | `false` | Cheat: the powers your villages give are always charged and stay on until you turn them off. |
| `fromdust.instant_pickup` | `false` | Cheat: the Breath fills up in one go. |
| `fromdust.mouse_cursor` | `true` | The mouse moves the Breath in the god view. |
| `fromdust.mouse_sensitivity` | `1` | Mouse speed for the Breath, 0.1 to 5. |
| `fromdust.save_slot` | `1` | Save slot, 1 to 5 (after a restart). |
| `fromdust.auto_backup` | `true` | Copies the save after every change. |
| `fromdust.speakers` | `auto` | `auto` (5.1 when the device has it) or `stereo` (after a restart). |
| `fromdust.subwoofer_bass` | `1` | Bass sent to the subwoofer, 0 (original) to 2. |
| `apu.center` / `apu.surround` | `1` | Level of the center and the rear speakers, 0 to 2. |
| `fromdust.pad_a` ... `pad_dpad_right` | itself | The button that acts as this one: `a b x y lb rb lt rt back start ls rs dpad_up dpad_down dpad_left dpad_right`. An older `pad_buttons` is taken over. |
| `gpu.resolution_scale_x` / `_y` | `1` | Internal resolution scale, 1 to 8 (2x gives 54 to 60 fps on an RTX 3070 laptop). |
| `gpu.anisotropic_override` | `5` (16x) | Texture filtering; this build sets 16x instead of the SDK's 4x. |
| `gpu.xenos.swap_post_effect` | `none` | `fxaa` or `fxaa_extreme` for post-process antialiasing. |

## Keyboard and mouse

On by default, next to any controller:

| Action | Keys | Controller |
| --- | --- | --- |
| Move the cursor (the Breath) | mouse, or W A S D | left stick |
| Speed up the cursor | Shift | X |
| Absorb matter | left mouse | LT |
| Release matter (both buttons: release all) | right mouse | RT |
| Zoom in on the selected man | Q | LB |
| Global view | E | RB |
| Use a power | 1 2 3 4 | D pad |
| Camera | arrow keys | right stick |
| Send a man / confirm | Space | A |
| Cancel / back | Backspace | B |
| Memory of the Tribe | Tab | Back |
| Pause | Return | Start |
| Fast forward | F6 | (`fromdust.fast_forward_button`) |

In the god view the mouse pointer is captured and moves the Breath at screen speed (`fromdust.mouse_sensitivity`, default 1); the camera follows it as with the stick. Moving the stick or WASD takes over, moving the mouse takes it back; menus and overlays free the pointer. `fromdust.mouse_cursor = false` turns this off. Rebind keys in Recomp Settings > Keyboard, or with the `hid.keybind_*` settings in the config file (several keys separated by commas).

## Build and run

```powershell
./tools/build_sdk.ps1                  # once: the patched SDK, into ../_Tools
./build.ps1                            # the program, without game code
cd out/build/win-amd64/Release
./FromDust.exe --prepare --game="<your package>"   # once, and after a change of the setup files
```

`./run.ps1 <run name> scripts/<script>.txt` starts the game in a small window and drives it with a test script. Every
run has a user folder of its own, so your saves are safe. It reads the package from the legacy
checkout next to this one, `../From Dust Recomp/from_Dust`: do not delete that folder.

The Linux version is built in a container (podman or docker), from the same SDK source folder that `tools/build_sdk.ps1` has patched:

```bash
tools/build_linux.sh ../_Tools/rexglue-sdk-src
tools/package_linux.sh
tools/package_appimage.sh
```

`tools/package.ps1 -Zip` makes the Windows release. How the launcher, the first setup and the game modules work is in
`docs/LAUNCHER.md`; the full history, findings and the SDK patches are in `docs/REXGLUE_TRIAL.md`.

## Licence

The code of this port is under the GNU General Public License, version 3 or later (`LICENSE`). A release also holds the
parts listed in `docs/THIRD_PARTY.md`, each under its own licence.

From Dust is a game by Ubisoft. This project is not connected with Ubisoft or Microsoft and holds nothing of the game.
