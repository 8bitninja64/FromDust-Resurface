# Thin wrapper: compiles the HLSL that our SDK patch adds to the byte headers the SDK includes.
# Only needed after a change to a shader (the patch contains the headers too).
param([string]$Source = "$PSScriptRoot/../../_Tools/rexglue-sdk-src")
$ErrorActionPreference = "Stop"
$fxc = Get-ChildItem "${env:ProgramFiles(x86)}/Windows Kits/10/bin/*/x64/fxc.exe" | Select-Object -Last 1
$shaders = Resolve-Path "$Source/src/gpu/xenos/host/shaders"
foreach ($shader in @("easu", "kGuestOutputEasuPS"), @("post", "kGuestOutputPostPS")) {
  & $fxc /nologo /T ps_5_1 /E main /O3 /Qstrip_debug /Vn $shader[1] `
    /Fh "$shaders/bytecode/d3d12_5_1/guest_output_$($shader[0])_ps.h" "$shaders/guest_output_$($shader[0]).ps.hlsl"
  if ($LASTEXITCODE) { throw "fxc failed" }
}
