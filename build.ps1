# Thin wrapper: Visual Studio environment (Clang 22+), then the project presets.
# Usage: ./build.ps1 [-Config Release|Debug|RelWithDebInfo]
param([string]$Config = "Release")
$ErrorActionPreference = "Stop"
. "$PSScriptRoot/tools/vsenv.ps1"
$patched = "$PSScriptRoot/../_Tools/rexglue-sdk-0.15.0-fromdust/win-amd64"   # tools/build_sdk.ps1
$sdk = if ($env:REXGLUE_SDK) { $env:REXGLUE_SDK } elseif (Test-Path $patched) { Resolve-Path $patched } else { Resolve-Path "$PSScriptRoot/../_Tools/rexglue-sdk-0.15.0/win-amd64" }
$env:PATH = "$sdk\bin;$env:PATH"
clang --version | Select-Object -First 1
cmake --preset win-amd64 "-DCMAKE_PREFIX_PATH=$sdk" "-Drexglue_DIR=$sdk/lib/cmake/rexglue"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build --preset "win-amd64-$($Config.ToLower())"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
# The game modules are made by the program itself, as on a player's PC: FromDust.exe --prepare --game=<package>.
& "$PSScriptRoot/tools/setup_files.ps1" -Folder "$PSScriptRoot/out/build/win-amd64/$Config" -Sdk $sdk
exit $LASTEXITCODE
