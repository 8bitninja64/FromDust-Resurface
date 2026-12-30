#!/bin/bash
# Packs the Linux release folder (tools/package_linux.sh makes it) as an AppImage; tools/linux/AppRun says how it runs.
#   tools/package_appimage.sh [work folder of build_linux.sh, default ~/fromdust-linux]
# Result: dist/FromDust-linux-x64.AppImage. Nothing is uploaded.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=${1:-$HOME/fromdust-linux}
src="$work/dist/FromDust" dir="$work/FromDust.AppDir" out="$root/dist/FromDust-linux-x64.AppImage"
[ -x "$src/FromDust" ] || { echo "pack first: tools/package_linux.sh" >&2; exit 1; }
mkdir -p "$work/downloads" "$root/dist"

# The two pinned downloads, checked by SHA-256.
fetch() {
  local file="$work/downloads/$1"
  [ -f "$file" ] || { curl -sSfL -o "$file.part" "$2"; mv "$file.part" "$file"; }
  echo "$3  $file" | sha256sum -c --quiet >&2 || { echo "$file does not match its SHA-256: delete it and run again" >&2; return 1; }
  echo "$file"
}
tool=$(fetch appimagetool-1.9.1 https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage \
  ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0)
runtime=$(fetch type2-runtime-20251108 https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
  2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d)
chmod +x "$tool"

rm -rf "$dir"
mkdir -p "$dir/usr/share"
cp -a "$src" "$dir/usr/share/FromDust"
cp "$root/tools/linux/AppRun" "$dir/AppRun"
chmod 755 "$dir/AppRun"
cp "$root/assets/icon/fromdust.svg" "$root/assets/icon/fromdust.png" "$dir/"
ln -s fromdust.png "$dir/.DirIcon"
cat > "$dir/fromdust.desktop" <<'D'
[Desktop Entry]
Type=Application
Name=From Dust
Comment=From Dust as a native program. Needs your own Xbox 360 copy.
Exec=FromDust
Icon=fromdust
Categories=Game;
Terminal=false
D
# Names exactly these files: another image of the same version installs its own.
id=$(cd "$src" && find . -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum | cut -c1-16)
printf '%s\n' "$id" > "$dir/usr/share/FromDust/.appimage"

rm -f "$out"
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$tool" --no-appstream --runtime-file "$runtime" "$dir" "$work/FromDust.AppImage" > "$work/appimage.log" 2>&1 \
  || { tail -20 "$work/appimage.log" >&2; exit 1; }
rm -rf "$dir"
mv "$work/FromDust.AppImage" "$out"
echo "packaged dist/${out##*/} ($(du -h "$out" | cut -f1))"
