# The launcher and the first setup

A release has no game code in it. `FromDust.exe` holds the port (window, menus, saves, all hooks); the
game's seven executables become DLLs on the player's PC, once, from the player's own copy.

File names here are those of Windows. On Linux the program is `FromDust`, the launcher `launcher`, a game module
`lib<name>.so`, and `setup` holds `rexglue` and `zig.tar.xz`. What else differs is under "Linux".

## What the player sees

1. `FromDust.exe` opens the **From Dust Launcher** (`launcher.exe` beside it).
2. The launcher asks for the folder with the game's Xbox 360 package (a file without an extension) or
   with the extracted game, and starts the setup: 5 to 10 minutes and about 1.5 GB for that time, 30 MB after.
3. Play. The launcher also has the settings, graphics presets, Safe Mode and diagnostics.

The game does not need the launcher: without `launcher.exe`, `FromDust.exe` asks for the package itself and
shows the setup in a console window. **Recomp Settings > Game > Open the launcher** goes back to it.

## The launcher

It is an unmodified [Recomp Hub](https://github.com/8bitninja64/recomp-hub) release (GPL-3.0-or-later), pinned
in `tools/fetch.ps1`. Everything about this game is in `recomp-hub.toml`. Do not change Recomp Hub for this game.

- **Settings** are in `FromDust.ini` beside the program, for the launcher, F1 and Recomp Settings alike. The file
  is the SDK's TOML: words are in single quotes, decimals written as the game does. A new menu item in
  `src/fromdust_menu_items.h` needs its row in the manifest. Keys are only in the game. Controller buttons
  (`kind = "button"`) are `fromdust.pad_*`, from the table in `src/fromdust_keys.h`.
  An old `fromdust.toml` is copied on the first start.
  The launcher starts a new file with `;` comments, which TOML does not know: the program turns them into `#`.
- **Pictures**: `src/fromdust_launcher_art.cpp` makes `user/launcher/background.png` (the key art) and `logo.png` from the
  player's own copy, in the setup and, when they are missing, at the game's start. They are textures in
  `data/BinX360/Gen_Common.lin.bf`, found by offset and checked by checksum. Another version of the game gets none, and the
  launcher keeps a plain look. No picture of the game ships.
- **F1** has the launcher's look: `src/fromdust_menu_look.h` holds the palette that the launcher makes from `[theme]`. Change
  both together. The Discord and Buy me a coffee buttons are in `src/fromdust_menu_links.cpp`, with the launcher's addresses.
- **Return**: `src/fromdust_launcher.cpp`. A waiting launcher gets the file named in `RECOMP_HUB_RETURN`; otherwise
  `launcher.exe --show-hub` starts.

## Command line

| | |
| --- | --- |
| `FromDust.exe` | opens the launcher; plays when there is none |
| `FromDust.exe --game=<package or folder> [settings]` | plays, after the setup if it was not done |
| `FromDust.exe --prepare --game=<...>` | the setup only; prints `progress` lines, exit code 2 for a wrong copy |
| `FromDust.exe --version` | |

`FROMDUST_NO_LAUNCHER=1` never opens the launcher. `FROMDUST_CODE=<folder>` keeps the game modules elsewhere.

## The setup (`src/fromdust_setup.cpp`)

Everything happens in `user/code/work`, which is deleted at the end:

1. `setup/zig.zip` is unpacked with Windows' own `tar`.
2. `rexglue codegen` reads the executables from inside the package and writes C++. The digests are checked
   against the version the hooks are made for (`src/fromdust_code.cpp`).
3. Zig compiles it, one file per CPU core as far as memory allows. The simulator modules use AVX2.
4. The seven DLLs and `ready.txt` go to `user/code`. `ready.txt` names the setup files: an update that changes
   them makes the modules again.

Cancelled or failed: the next run goes on with what was compiled.

After any update the launcher asks for the setup again, because it also checks the program itself. That takes a
second when the modules still fit.

## Linux

- `tools/build_linux.sh` builds the patched SDK and the program in an Ubuntu 24.04 container, the oldest system the SDK
  supports. `tools/package_linux.sh` packs them, and leaves the rows between `# windows-only` and `# end windows-only`
  out of `recomp-hub.toml`: FSR, HDR and texture packs are in the Direct3D 12 renderer only. F1 and Recomp Settings
  leave the same items out (`src/fromdust_menu_items.h`).
- Program and modules have the same C++ ABI there, but different standard libraries (libstdc++, and Zig's libc++), so
  the rule below holds as well. The modules link against the SDK's libraries directly, without `.def` files.
- The program exports `FromdustBindLinks` only; the modules hide everything but the two functions the SDK looks up.
- The SDK finds a module under a name with a folder in it through `patches/rexglue-sdk-0.15.0-linux.patch`.
- `tools/package_appimage.sh` packs the same folder as an AppImage. The launcher, the setup and updates need a folder that can be
  written, so its `AppRun` (`tools/linux/AppRun`) installs the files to `~/.local/share/FromDust` (`FROMDUST_HOME` changes
  it) and starts them there. It installs again after a cut-off installation, or when the image is another build that is
  not older than the installed program; the launcher may have updated that since. The launcher's updates use the tar.xz.
- The compiler is started in the program's process group, which the launcher ends when the player cancels.

## The boundary (`src/fromdust_links.h`)

The program is built with Microsoft's C++ ABI and the modules with Zig's (Itanium), so only plain C functions and
plain structs cross:

- Hooks: the list in `src/fromdust_links.h`. **A new hook, or a call of a game function, needs its address
  there.** `src/module/module_glue.cpp` (compiled into each module) sends the function through a pointer that
  the program sets; `src/fromdust_links.cpp` is the other half.
- `src/module/include` stands in for the three SDK headers whose C++ classes differ between the two ABIs (the
  virtual destructor of `IFunctionRegistrar` takes two vtable slots instead of one).
- `src/module/*.def` name the SDK functions the generated code calls. After an SDK update, check them.

## Making a release

```powershell
./build.ps1
./tools/package.ps1 -Zip
```

```bash
tools/build_linux.sh ../_Tools/rexglue-sdk-src
tools/package_linux.sh
tools/package_appimage.sh
```

`dist/FromDust-windows-x64.zip` (about 117 MB) and `dist/FromDust-linux-x64.tar.xz` (about 75 MB). These names are in
`[updates]` of `recomp-hub.toml`: the launcher looks for them in the newest GitHub release, whose tag must be the
version in `CMakeLists.txt` (`v0.1.0`), and installs only files that GitHub shows a SHA-256 for. The scripts refuse files made from the game. Before publishing,
unzip it into a folder with a space, brackets and an umlaut in its name, and run the setup from the launcher.
