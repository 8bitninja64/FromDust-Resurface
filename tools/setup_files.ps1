# Puts the launcher and what the first setup needs (<Folder>/setup) beside the program. build.ps1 does it for the build
# folder, tools/package.ps1 for a release.
param([Parameter(Mandatory)][string]$Folder, [Parameter(Mandatory)][string]$Sdk)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$setup = "$Folder/setup"
New-Item -ItemType Directory -Force "$setup/module/include" | Out-Null
Copy-Item -LiteralPath "$Sdk/bin/rexglue.exe", "$root/fromdust_manifest.toml", "$root/src/fromdust_links.h" $setup -Force
Copy-Item -Path "$root/src/module/*" "$setup/module" -Recurse -Force
foreach ($name in "rex", "simde", "tracy") {
  robocopy "$Sdk/include/$name" "$setup/include/$name" /MIR /NJH /NJS /NDL /NFL /NP | Out-Null
  if ($LASTEXITCODE -ge 8) { throw "copying the SDK headers failed ($LASTEXITCODE)" }
}
$global:LASTEXITCODE = 0
# Names the SDK and the compiler: other ones make the game modules again (fromdust_code::CodeId).
$headers = Get-ChildItem "$setup/include" -Recurse -File | Sort-Object { $_.FullName.Substring($setup.Length).ToLowerInvariant() }
$sums = ($headers | ForEach-Object { (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash }) -join ""
$bytes = [Text.Encoding]::ASCII.GetBytes($sums + (Get-FileHash -LiteralPath "$setup/rexglue.exe").Hash)
$sdkId = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($bytes)).Replace("-", "").Substring(0, 16)
$zig = & "$PSScriptRoot/fetch.ps1" zig
if (-not (Test-Path "$setup/zig.zip") -or (Get-Item "$setup/zig.zip").Length -ne (Get-Item $zig).Length) { Copy-Item -LiteralPath $zig "$setup/zig.zip" -Force }
[IO.File]::WriteAllText("$setup/setup-id.txt", "sdk $sdkId`nzig $(Split-Path $zig -Leaf)`n")

# The launcher beside the program: an unmodified Recomp Hub release and what it knows of the game.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$hub = [IO.Compression.ZipFile]::OpenRead((& "$PSScriptRoot/fetch.ps1" launcher))
try {
  $entry = $hub.Entries | Where-Object { $_.FullName -match '^[^/]+/recomp-hub\.exe$' }
  $program = Join-Path (Resolve-Path -LiteralPath $Folder) "launcher.exe"
  if (-not (Test-Path -LiteralPath $program) -or (Get-Item -LiteralPath $program).Length -ne $entry.Length) {
    [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $program, $true)
  }
} finally { $hub.Dispose() }
Copy-Item -LiteralPath "$root/recomp-hub.toml" $Folder -Force
