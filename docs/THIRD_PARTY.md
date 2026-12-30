# Third-party parts of a release

The port itself is GPL-3.0-or-later (`LICENSE` beside the program). File names are those of Windows; on Linux `rex*.dll` is `librex*.so`, and
programs have no `.exe`.

| Part | What it is | Licence |
|---|---|---|
| `rex*.dll`, `setup/include/rex` | ReXGlue SDK 0.15.0 (https://github.com/rexglue/rexglue-sdk) with the changes in `rexglue-sdk-changes/` | BSD-3-Clause, `rexglue-sdk.txt`; its parts in the folders beside this file |
| `setup/rexglue.exe` | ReXGlue's recompiler, a program of its own | GPL-2.0-or-later, `rexglue-COPYING.txt`, `rexglue-NOTICE.txt`; source: the SDK repository, tag v0.15.0, plus `rexglue-sdk-changes/` |
| `SDL3.dll`, `TracyClient.dll` | SDL 3.4.14 (https://libsdl.org), Tracy | Zlib, BSD-3-Clause; in the folders beside this file |
| `setup/zig.zip` (Linux: `zig.tar.xz`) | The unmodified Zig 0.17.1 release (https://ziglang.org), used once to compile the game's code | MIT, `zig.txt`; the licences of mingw-w64, libc++, musl, glibc and others are inside the archive |
| `launcher.exe` | Recomp Hub 0.4.0, unmodified (https://github.com/8bitninja64/recomp-hub) | GPL-3.0-or-later, `LICENSE-launcher.txt`, `THIRD_PARTY_NOTICES.txt` |
| `msvcp140*.dll`, `vcruntime140*.dll` | Microsoft Visual C++ runtime (Windows only) | Microsoft's redistribution terms |
| The start of `FromDust-linux-x64.AppImage` | AppImage type 2 runtime 20251108, unmodified (https://github.com/AppImage/type2-runtime) | MIT; it holds squashfuse, libfuse, zstd, zlib, mimalloc and musl under their own licences, see that repository |
| The mug on F1's "Buy me a coffee" button, built into `FromDust.exe` | Ko-fi's animated "Rainbow mug" (https://ko-fi.com) | Belongs to Ko-fi; Ko-fi's terms for its brand material apply. Projects that reuse this code should remove it (`assets/ko-fi`) |

From Dust is a game by Ubisoft. Nothing of it is in a release.
