# Thin wrapper: start the game in a small window, drive it with a script, stop it.
# Usage: ./run.ps1 <run name> <script> [extra --setting=value ...]
param([Parameter(Mandatory)][string]$Name, [Parameter(Mandatory)][string]$Script,
      [Parameter(ValueFromRemainingArguments)][string[]]$Extra)
$ErrorActionPreference = "Stop"
$game = if ($env:FROMDUST_GAME) { $env:FROMDUST_GAME } else { Resolve-Path "$PSScriptRoot/../From Dust Recomp/from_Dust" }
# FROMDUST_BUILD=RelWithDebInfo runs that build (symbols for tools/sampler.cpp).
$build = if ($env:FROMDUST_BUILD) { $env:FROMDUST_BUILD } else { "Release" }
$exe = "$PSScriptRoot/out/build/win-amd64/$build/fromdust.exe"
$out = "$PSScriptRoot/runs/$Name"
New-Item -ItemType Directory -Force $out | Out-Null
# Start every run from a fresh profile so runs are comparable (FROMDUST_KEEP_PROFILE=1 keeps
# the current one). The old profile is moved into the run folder, never deleted.
$profile = "$(Split-Path $exe)/user/58410A91/profile"
if ((Test-Path $profile) -and -not $env:FROMDUST_KEEP_PROFILE) { Move-Item $profile "$out/previous-profile" }
$arguments = @("--title.game_root=`"$game`"", "--ui.fullscreen=false", "--ui.resolution=960x540",
"--hid.mnk_mode=true", "--app.log_root=`"$out`"", "--log.file_name=game.log")
if ($Extra) { $arguments += $Extra }
$process = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -WorkingDirectory (Split-Path $exe)
try {
  & "$PSScriptRoot/out/tools/drive.exe" fromdust $Script $out | Tee-Object "$out/drive.txt"
} finally {
  if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
}
