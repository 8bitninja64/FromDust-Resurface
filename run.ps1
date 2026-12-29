# Thin wrapper: start the game in a small window, drive it with a script, stop it.
# Usage: ./run.ps1 <run name> <script> [extra --setting=value ...]
# Every run has a user folder of its own (runs/<name>/user), so the player's saves are never touched.
# FROMDUST_PROFILE=<profile folder> starts it with a copy of that profile instead of an empty one.
param([Parameter(Mandatory)][string]$Name, [Parameter(Mandatory)][string]$Script,
      [Parameter(ValueFromRemainingArguments)][string[]]$Extra)
$ErrorActionPreference = "Stop"
$game = if ($env:FROMDUST_GAME) { $env:FROMDUST_GAME } else { Resolve-Path "$PSScriptRoot/../From Dust Recomp/from_Dust" }
# FROMDUST_BUILD=RelWithDebInfo runs that build (symbols for tools/sampler.cpp).
$build = if ($env:FROMDUST_BUILD) { $env:FROMDUST_BUILD } else { "Release" }
$exe = "$PSScriptRoot/out/build/win-amd64/$build/FromDust.exe"
$out = "$PSScriptRoot/runs/$Name"
if (Test-Path "$out/user") { Remove-Item -Recurse -Force "$out/user" }
New-Item -ItemType Directory -Force "$out/user/58410A91" | Out-Null
if ($env:FROMDUST_PROFILE) { Copy-Item -Recurse $env:FROMDUST_PROFILE "$out/user/58410A91/profile" }
$arguments = @("--game=`"$game`"", "--app.user_root=`"$out/user`"", "--ui.fullscreen=false", "--ui.resolution=960x540",
"--hid.mnk_mode=true", "--app.log_root=`"$out`"", "--log.file_name=game.log")
if ($Extra) { $arguments += $Extra }
$process = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -WorkingDirectory (Split-Path $exe)
try {
  & "$PSScriptRoot/out/tools/drive.exe" "From Dust 0" $Script $out | Tee-Object "$out/drive.txt"
} finally {
  if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
}
