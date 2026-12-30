# Making a release

Nothing here runs by itself: there is no release workflow, and publishing is the owner's step.

1. Version in `CMakeLists.txt` (`project(... VERSION)`), and a chapter with the same number in `CHANGELOG.md`.
2. Build and pack: `./build.ps1`, `./tools/package.ps1 -Zip`, then in Linux or WSL `tools/build_linux.sh` and
   `tools/package_linux.sh` and `tools/package_appimage.sh`.
3. Test all three files from a new folder with a space, brackets and an umlaut in its name: launcher, first setup, title,
   a map, save, exit; then unpack over the version before it: saves, settings and game code must stay.
4. `sha256sum dist/FromDust-*` goes into the release text.
5. Publish: tag `v<version>` on the tested commit, a GitHub release with exactly these three files:
   `FromDust-windows-x64.zip`, `FromDust-linux-x64.tar.xz` and `FromDust-linux-x64.AppImage`. The launcher looks for the first two, reads the version from
   the tag and compares it with `FromDust --version`. A release marked as a pre-release reaches only players who chose
   the experimental channel.
6. Update from the version before it through the launcher, once.

The launcher can only see releases of a public repository.
