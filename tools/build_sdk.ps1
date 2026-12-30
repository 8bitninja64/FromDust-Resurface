# Thin wrapper: builds the patched ReXGlue SDK used by this trial.
# Result: <_Tools>/rexglue-sdk-0.15.0-fromdust = the prebuilt v0.15.0 SDK with its D3D12 backend
# (bin/rexgpu-xenos-d3d12.dll) rebuilt from source with patches/rexglue-sdk-0.15.0-raw16.patch
# and the -32 clamp from tools/patch_resolve_clamp.cpp. Its SDL input driver (bin/rexhid-sdl3.dll) is rebuilt
# with patches/rexglue-sdk-0.15.0-input-deadlock.patch. patches/rexglue-sdk-0.15.0-graphics.patch adds
# FSR, HDR and texture packs to the D3D12 backend (its shaders: tools/compile_shaders.ps1).
# patches/rexglue-sdk-0.15.0-linux.patch is for the Linux build (tools/build_linux.sh), which takes the same
# source folder. Its Vulkan backend is rebuilt here too: the 16-bit fix is in the code both share, and its
# shaders have the -32 clamp already.
# Needs: the SDK source at tag v0.15.0 with submodules (git submodule update --init --depth 1),
# LLVM 22 (ReXGlue refuses older Clang on Windows), VS 2022 Build Tools for the Windows SDK.
param(
  [string]$Source = "$PSScriptRoot/../../_Tools/rexglue-sdk-src",
  [string]$Prebuilt = "$PSScriptRoot/../../_Tools/rexglue-sdk-0.15.0/win-amd64",
  [string]$Llvm = "$PSScriptRoot/../../_Tools/llvm-22.1.8/bin",
  [string]$Output = "$PSScriptRoot/../../_Tools/rexglue-sdk-0.15.0-fromdust/win-amd64"
)
$ErrorActionPreference = "Stop"
$root = Resolve-Path "$PSScriptRoot/.."
. "$PSScriptRoot/vsenv.ps1"
$env:PATH = "$(Resolve-Path $Llvm);$env:PATH"

# Patch the source once (the branch keeps the result).
Push-Location $Source
try {
  if (-not (Select-String -Quiet -Path src/gpu/xenos/draw_state.cpp -Pattern "raw_16_16_integer")) {
    git apply "$root/patches/rexglue-sdk-0.15.0-raw16.patch"
    if ($LASTEXITCODE) { throw "git apply failed" }
  }
  if (-not (Select-String -Quiet -Path src/hid/sdl3/sdl3_input_driver.cpp -Pattern "pump_queued")) {
    git apply "$root/patches/rexglue-sdk-0.15.0-input-deadlock.patch"
    if ($LASTEXITCODE) { throw "git apply failed" }
  }
  if (-not (Select-String -Quiet -Path src/gpu/xenos/xenos_settings.h -Pattern "present_fsr")) {
    git apply "$root/patches/rexglue-sdk-0.15.0-graphics.patch"
    if ($LASTEXITCODE) { throw "git apply failed" }
  }
  if (-not (Select-String -Quiet -Path src/base/library_name.cpp -Pattern "parent_path")) {
    git apply "$root/patches/rexglue-sdk-0.15.0-linux.patch"
    if ($LASTEXITCODE) { throw "git apply failed" }
  }
} finally { Pop-Location }

$tools = "$root/out/tools"
New-Item -ItemType Directory -Force $tools | Out-Null
clang-cl /nologo /O2 /EHsc /std:c++20 "$root/tools/patch_resolve_clamp.cpp" "$Source/thirdparty/dxbc/DXBCChecksum.cpp" `
  /I"$Source/thirdparty/dxbc" /Fe:"$tools/patch_resolve_clamp.exe" /Fo:"$tools/"
if ($LASTEXITCODE) { throw "patch_resolve_clamp build failed" }
& "$tools/patch_resolve_clamp.exe" "$Source/src/gpu/xenos/shaders/bytecode/d3d12_5_1"
if ($LASTEXITCODE) { throw "patch_resolve_clamp failed" }

Push-Location $Source
try {
  if (-not (Test-Path out/build/win-amd64/build.ninja)) {
    cmake --preset win-amd64 -DREXGLUE_BUILD_TESTS=OFF
    if ($LASTEXITCODE) { throw "SDK configure failed" }
  }
  cmake --build out/build/win-amd64 --config Release --target rexgpu-xenos-d3d12 rexgpu-xenos-vulkan rexhid-sdl3
  if ($LASTEXITCODE) { throw "SDK build failed" }
} finally { Pop-Location }

if (-not (Test-Path $Output)) {
  New-Item -ItemType Directory -Force (Split-Path $Output) | Out-Null
  Copy-Item -Recurse $Prebuilt $Output
}
foreach ($dll in "rexgpu-xenos-d3d12.dll", "rexgpu-xenos-vulkan.dll", "rexhid-sdl3.dll") {
  Copy-Item -Force "$Source/out/win-amd64/Release/$dll" "$Output/bin/"
}
"patched SDK: $(Resolve-Path $Output)"
