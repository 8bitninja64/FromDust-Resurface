# Assembles the Windows release (dist/FromDust) WITHOUT any game code: the program, what its first
# start makes the game's code with from the player's own copy, and the launcher. Build first (build.ps1).
#   powershell -ExecutionPolicy Bypass -File tools/package.ps1 [-Zip]
# -Zip also writes dist/FromDust-windows-x64.zip. Nothing is uploaded.
param([string]$Out = "dist/FromDust", [switch]$Zip)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
Add-Type -AssemblyName System.IO.Compression.FileSystem
$sdk = "$root/../_Tools/rexglue-sdk-0.15.0-fromdust/win-amd64"
$bin = "$root/out/build/win-amd64/Release"
if (-not (Test-Path "$bin/FromDust.exe")) { throw "build the release first: .\build.ps1" }
if (Test-Path $Out) { Remove-Item -Recurse -Force $Out }
$licenses = "$Out/licenses"
New-Item -ItemType Directory -Force $licenses | Out-Null

# The program and its libraries: a fixed list, so nothing else of the build folder gets in. The C++
# runtime ships beside it, as Microsoft permits, so the player installs nothing.
foreach ($name in "FromDust.exe", "SDL3.dll", "TracyClient.dll", "rexapp.dll", "rexapu.dll", "rexapu-sdl3.dll", "rexbase.dll",
    "rexfilesystem.dll", "rexgpu.dll", "rexgpu-xenos-d3d12.dll", "rexgpu-xenos-vulkan.dll", "rexgpu-xenos-null.dll", "rexhid.dll",
    "rexhid-sdl3.dll", "rexhid-xinput.dll", "rexkernel.dll", "rexppc.dll", "rexui.dll", "rexui-sdl3.dll", "rexxam.dll", "rexxbdm.dll") {
  Copy-Item -LiteralPath "$bin/$name" $Out
}
$redist = Get-ChildItem "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\*\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT" -Directory |
  Sort-Object FullName -Descending | Select-Object -First 1
if (-not $redist) { throw "the Visual C++ redistributable folder was not found" }
foreach ($name in "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll", "msvcp140_atomic_wait.dll", "vcruntime140.dll", "vcruntime140_1.dll") {
  Copy-Item -LiteralPath "$($redist.FullName)/$name" $Out
}
& "$PSScriptRoot/setup_files.ps1" -Folder $Out -Sdk $sdk
Copy-Item -LiteralPath "README.md", "LICENSE", "CHANGELOG.md" $Out

# The launcher's licences (setup_files.ps1 has put the launcher itself there).
$hub = [IO.Compression.ZipFile]::OpenRead((& "$PSScriptRoot/fetch.ps1" launcher))
try {
  foreach ($pair in ("LICENSE", "LICENSE-launcher.txt"), ("THIRD_PARTY_NOTICES.txt", "THIRD_PARTY_NOTICES.txt")) {
    $entry = $hub.Entries | Where-Object { $_.FullName -match "^[^/]+/$([regex]::Escape($pair[0]))$" }
    [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, (Join-Path (Resolve-Path $Out) $pair[1]))
  }
} finally { $hub.Dispose() }

# Licences: the SDK and its parts, rexglue.exe (GPL-2.0-or-later) with the changes made to the SDK, Zig.
Copy-Item -Path "$sdk/licenses/*" $licenses -Recurse
Rename-Item "$licenses/LICENSE" "rexglue-sdk.txt"
Copy-Item -LiteralPath "$sdk/bin/rexglue-COPYING.txt", "$sdk/bin/rexglue-NOTICE.txt" $licenses
Copy-Item -LiteralPath "patches" "$licenses/rexglue-sdk-changes" -Recurse
$zigZip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path "$Out/setup/zig.zip").Path)
try {
  $entry = $zigZip.Entries | Where-Object { $_.FullName -match '^[^/]+/LICENSE$' }
  [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, (Join-Path (Resolve-Path $licenses) "zig.txt"))
} finally { $zigZip.Dispose() }
Copy-Item -LiteralPath "docs/THIRD_PARTY.md" "$licenses/README.md"

# Nothing taken or made from the game may be in the package.
$bad = Get-ChildItem -Recurse -File $Out | Where-Object {
  $_.Name -match '^fromdust_(default|galileo.*|dustai.*|recomp.*|init|register)\b' -or $_.Name -in "ready.txt", "game.txt", "FromDust.ini", "fromdust.toml" -or
  $_.Extension -in ".xex", ".bf", ".sav", ".pdb", ".jpg", ".png" -or ($_.Extension -eq ".lib" -and $_.Name -ne "COPYING.LIB") -or ($_.Extension -eq ".zip" -and $_.Name -ne "zig.zip") -or
  ($_.Extension -eq "" -and $_.Length -gt 1MB) }
if ($bad) { throw "game data or build leftovers in the package: $($bad.FullName -join ', ')" }
if (Test-Path "$Out/user") { throw "a user folder is in the package" }
Write-Host "packaged $Out ($([math]::Round((Get-ChildItem -Recurse $Out | Measure-Object Length -Sum).Sum / 1MB)) MB)"
if ($Zip) {
  $file = "$root/$Out-windows-x64.zip"
  if (Test-Path $file) { Remove-Item -Force $file }
  # Windows PowerShell writes folder names with backslashes otherwise, which the zip format does not allow.
  [AppContext]::SetSwitch('Switch.System.IO.Compression.ZipFile.UseBackslash', $false)
  [IO.Compression.ZipFile]::CreateFromDirectory((Resolve-Path $Out).Path, $file, [IO.Compression.CompressionLevel]::Optimal, $true)
  Write-Host "zipped $file ($([math]::Round((Get-Item $file).Length / 1MB, 1)) MB)"
}
