#!/bin/bash
# Builds the Linux version in an Ubuntu 24.04 container (tools/linux/Containerfile), so that it runs on every
# distribution with glibc 2.38 or newer. Needs podman or docker; nothing else is installed.
#   tools/build_linux.sh <ReXGlue SDK source, or - when it is built already> [work folder, default ~/fromdust-linux]
# The source is the one tools/build_sdk.ps1 uses: tag v0.15.0 with submodules and patches/ applied.
# Result: <work folder>/build/linux-amd64/Release and <work folder>/sdk. tools/package_linux.sh packs them.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
source=${1:?the ReXGlue SDK source folder}
work=${2:-$HOME/fromdust-linux}
engine=$(command -v podman || command -v docker)
mkdir -p "$work"
"$engine" build -q -t fromdust-build "$root/tools/linux"
inside() { "$engine" run --rm -v "$work:/w" fromdust-build bash -ec "$1"; }

# Copies in the work folder: building on a mounted Windows drive takes many times longer.
rsync -a --delete "$root/CMakeLists.txt" "$root/CMakePresets.json" "$root/src" "$root/assets" "$work/src/"
if [ "$source" != - ]; then
rsync -a --delete --exclude /out --exclude .git "$source/" "$work/sdk-src/"
# The SDK takes its version from Git and refuses submodules without their .git file.
inside 'cd /w/sdk-src
  for d in thirdparty/*/; do [ -e "$d/.git" ] || echo "gitdir: ../../.git" > "$d/.git"; done
  if [ ! -d .git ]; then git init -q; git -c user.name=build -c user.email=build@localhost commit -q --allow-empty -m "SDK"; git tag v0.15.0; fi
  git config --global --add safe.directory "*"
  cmake --preset linux-amd64 -DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 -DREXGLUE_BUILD_TESTS=OFF \
    -DREXGLUE_GCC_INSTALL_DIR=/usr/lib/gcc/x86_64-linux-gnu/13 -DCMAKE_INSTALL_PREFIX=/w/sdk
  cmake --build out/build/linux-amd64 --config Release --target install --parallel'
fi
inside 'cd /w/src
  cmake --preset linux-amd64 -B /w/build/linux-amd64 -DCMAKE_PREFIX_PATH=/w/sdk
  cmake --build /w/build/linux-amd64 --config Release --parallel'
