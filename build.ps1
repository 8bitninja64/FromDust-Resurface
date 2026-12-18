# Thin wrapper: Visual Studio environment (Clang 22+), then the project presets.
# Usage: ./build.ps1 [-Config Release|Debug|RelWithDebInfo]
param([string]$Config = "Release")
$ErrorActionPreference = "Stop"
. "$PSScriptRoot/tools/vsenv.ps1"
$sdk = if ($env:REXGLUE_SDK) { $env:REXGLUE_SDK } else { Resolve-Path "$PSScriptRoot/../_Tools/rexglue-sdk-0.15.0/win-amd64" }
$env:PATH = "$sdk\bin;$env:PATH"
clang --version | Select-Object -First 1
cmake --preset win-amd64 "-DCMAKE_PREFIX_PATH=$sdk"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build --preset "win-amd64-$($Config.ToLower())"
exit $LASTEXITCODE
