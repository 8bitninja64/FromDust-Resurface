# Puts what the first setup needs beside the program: <Folder>/setup. build.ps1 does it for the build
# folder , tools/package.ps1 for a release.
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
