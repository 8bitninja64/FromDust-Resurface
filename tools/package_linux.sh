#!/bin/bash
# Assembles the Linux release WITHOUT any game code, the counterpart of package.ps1: the program, what its first
# start makes the game's code with from the player's own copy, and the launcher. Build first (build_linux.sh).
#   tools/package_linux.sh [work folder of build_linux.sh, default ~/fromdust-linux]
# Result: <work folder>/dist/FromDust and dist/FromDust-linux-x64.tar.xz here. Nothing is uploaded.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=${1:-$HOME/fromdust-linux}
bin="$work/build/linux-amd64/Release" sdk="$work/sdk" out="$work/dist/FromDust"
[ -x "$bin/FromDust" ] || { echo "build first: tools/build_linux.sh" >&2; exit 1; }
rm -rf "$out"
mkdir -p "$out/setup/module" "$out/setup/include" "$out/licenses" "$work/downloads"

# The two pinned downloads (tools/fetch.ps1 has the Windows ones), checked by SHA-256.
fetch() {
  local file="$work/downloads/${1##*/}"
  [ -f "$file" ] || { curl -sSfL -o "$file.part" "$1"; mv "$file.part" "$file"; }
  echo "$2  $file" | sha256sum -c --quiet >&2 || { echo "$file does not match its SHA-256: delete it and run again" >&2; return 1; }
  echo "$file"
}
zig=$(fetch https://ziglang.org/download/0.17.1/zig-x86_64-linux-0.17.1.tar.xz \
  3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a)
hub=$(fetch https://github.com/8bitninja64/recomp-hub/releases/download/v0.4.0/recomp-hub-0.4.0-linux-x64.tar.gz \
  193cfeffaf2aa39e2afa104cef235047b990d697c83fdfb671dbd8f6068af281)

# The program and its libraries: a fixed list, so nothing else of the build folder gets in.
for name in FromDust libSDL3.so.0 libTracyClient.so librexapp.so librexapu.so librexapu-sdl3.so librexbase.so \
    librexfilesystem.so librexgpu.so librexgpu-xenos-null.so librexgpu-xenos-vulkan.so librexhid.so librexhid-sdl3.so \
    librexkernel.so librexppc.so librexui.so librexui-sdl3.so librexxam.so librexxbdm.so; do
  cp -L "$bin/$name" "$out/$name"
  strip --strip-unneeded "$out/$name"
done
cp "$root/README.md" "$root/LICENSE" "$root/CHANGELOG.md" "$out/"

# What the setup makes the game's code with (tools/setup_files.ps1 for Windows).
cp -L "$sdk/bin/rexglue" "$out/setup/"
strip "$out/setup/rexglue"
cp "$root/fromdust_manifest.toml" "$root/src/fromdust_links.h" "$out/setup/"
cp -r "$root/src/module/include" "$root/src/module/module_glue.cpp" "$out/setup/module/"
cp -r "$sdk/include/rex" "$sdk/include/simde" "$sdk/include/tracy" "$out/setup/include/"
cp "$zig" "$out/setup/zig.tar.xz"
# Names the SDK and the compiler: other ones make the game modules again (fromdust_code::CodeId).
id=$(cd "$out/setup" && find include rexglue -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum | cut -c1-16)
printf 'sdk %s\nzig %s\n' "$id" "${zig##*/}" > "$out/setup/setup-id.txt"

# The launcher, an unmodified Recomp Hub release, and what it knows of the game.
hubfile() { tar -xzOf "$hub" "$(basename "$hub" .tar.gz)/$1"; }
hubfile recomp-hub > "$out/launcher"
chmod +x "$out/launcher"
hubfile LICENSE > "$out/LICENSE-launcher.txt"
hubfile THIRD_PARTY_NOTICES.txt > "$out/THIRD_PARTY_NOTICES.txt"
sed '/^# windows-only/,/^# end windows-only/d' "$root/recomp-hub.toml" > "$out/recomp-hub.toml"

# Licences: the SDK and its parts, rexglue (GPL-2.0-or-later) with the changes made to the SDK, Zig.
cp -r "$sdk/licenses/." "$out/licenses/"
mv "$out/licenses/LICENSE" "$out/licenses/rexglue-sdk.txt"
cp "$sdk/bin/rexglue-COPYING.txt" "$sdk/bin/rexglue-NOTICE.txt" "$out/licenses/"
cp -r "$root/patches" "$out/licenses/rexglue-sdk-changes"
tar -xJOf "$zig" "$(basename "$zig" .tar.xz)/LICENSE" > "$out/licenses/zig.txt"
cp "$root/docs/THIRD_PARTY.md" "$out/licenses/README.md"
find "$out" -type f -exec chmod 644 {} +
chmod 755 "$out/FromDust" "$out/launcher" "$out/setup/rexglue"

# Nothing taken or made from the game may be in the package.
bad=$(find "$out" \( -name 'libfromdust_*' -o -name 'fromdust_init*' -o -name 'fromdust_recomp*' -o -name 'fromdust_register*' -o -name ready.txt \
  -o -name game.txt -o -name FromDust.ini -o -name fromdust.toml -o -iname '*.xex' -o -name '*.bf' -o -iname '*.sav' -o -name '*.jpg' \
  -o -name '*.png' -o -name user \))
[ -z "$bad" ] || { echo "game data or build leftovers in the package: $bad" >&2; exit 1; }
missing=$(for f in "$out/FromDust" "$out"/*.so* "$out/setup/rexglue"; do LD_LIBRARY_PATH="$out" ldd "$f"; done | grep 'not found' | sort -u || true)
[ -z "$missing" ] || { echo "a library is missing: $missing" >&2; exit 1; }
echo "needs glibc $(objdump -T "$out/FromDust" "$out"/*.so* | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)," \
  "$(objdump -T "$out/FromDust" "$out"/*.so* | grep -o 'GLIBCXX_[0-9.]*' | sort -uV | tail -1)"
mkdir -p "$root/dist"
tar -C "$work/dist" --owner=0 --group=0 -c FromDust | xz -T0 -6 > "$root/dist/FromDust-linux-x64.tar.xz"
echo "packaged dist/FromDust-linux-x64.tar.xz ($(du -h "$root/dist/FromDust-linux-x64.tar.xz" | cut -f1))"
