# The two pinned downloads of a build, kept in out/downloads and checked by SHA-256. Prints the file.
#   zig       compiles the game's code on the player's PC (src/fromdust_setup.cpp)
#   launcher  Recomp Hub, shipped unmodified as launcher.exe (docs/LAUNCHER.md)
# For a newer launcher change its line to the values of the new release.
param([Parameter(Mandatory)][ValidateSet("zig", "launcher")][string]$What)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$url, $sha = @{
  zig      = "https://ziglang.org/download/0.17.1/zig-x86_64-windows-0.17.1.zip",
             "b03f477a1943673e02aca0f570e8030dffd536ce1f45cbc4d3326ec31159562e"
  launcher = "https://github.com/8bitninja64/recomp-hub/releases/download/v0.4.0/recomp-hub-0.4.0-windows-x64.zip",
             "06fc9f382a86d9eac14049611c36470e80dbce06c890f97dca5cd34a306ca0e9"
}[$What]
$folder = Join-Path (Split-Path -Parent $PSScriptRoot) "out/downloads"
New-Item -ItemType Directory -Force $folder | Out-Null
$file = Join-Path $folder (Split-Path $url -Leaf)
if (-not (Test-Path -LiteralPath $file)) { Invoke-WebRequest $url -OutFile "$file.part" -UseBasicParsing; Move-Item -LiteralPath "$file.part" $file }
$got = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
if ($got -ne $sha) { throw "$file does not match its SHA-256 ($got): delete it and run again" }
$file
