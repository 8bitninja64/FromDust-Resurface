# Thin wrapper: start the game in a small window, drive it with a script, stop it.
# Usage: ./run.ps1 <run name> <script> [extra --setting=value ...]
param([Parameter(Mandatory)][string]$Name, [Parameter(Mandatory)][string]$Script,
      [Parameter(ValueFromRemainingArguments)][string[]]$Extra)
$ErrorActionPreference = "Stop"
$game = if ($env:FROMDUST_GAME) { $env:FROMDUST_GAME } else { Resolve-Path "$PSScriptRoot/../From Dust Recomp/from_Dust" }
$exe = "$PSScriptRoot/out/build/win-amd64/Release/fromdust.exe"
$out = "$PSScriptRoot/runs/$Name"
New-Item -ItemType Directory -Force $out | Out-Null
# Start every run from a fresh profile: a title profile blob left by an earlier run sometimes
# makes the game report a corrupted file at the title (see docs/REXGLUE_TRIAL.md). The old
# blob is moved into the run folder, never deleted.
$profile = "$(Split-Path $exe)/user/58410A91/profile"
if (Test-Path $profile) { Move-Item $profile "$out/previous-profile" }
$arguments = @("--title.game_root=`"$game`"", "--ui.fullscreen=false", "--ui.resolution=960x540",
"--hid.mnk_mode=true", "--app.log_root=`"$out`"", "--log.file_name=game.log")
if ($Extra) { $arguments += $Extra }
$process = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -WorkingDirectory (Split-Path $exe)
try {
  & "$PSScriptRoot/out/tools/drive.exe" fromdust $Script $out | Tee-Object "$out/drive.txt"
} finally {
  if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
}
