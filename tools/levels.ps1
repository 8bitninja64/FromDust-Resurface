# Test every story map with the unlock-all cheat: one run per map (runs/lvl<N>), each boots with the
# current profile, walks the map-screen cursor to map N, loads it and drives the god view.
param([int[]]$Maps = 1..13, [string]$Prefix = "lvl")
$env:FROMDUST_KEEP_PROFILE = "1"
foreach ($m in $Maps) {
  $name = "$Prefix$m"
  $dir = "$PSScriptRoot/../runs/$name"
  New-Item -ItemType Directory -Force $dir | Out-Null
  # Cursor path (short taps; a long press repeats): right x5 = maps 2-6, down = 7, left x6 = 8-13.
  $nav = @()
  if ($m -ge 2) { $nav += @("d") * [Math]::Min($m - 1, 5) }
  if ($m -ge 7) { $nav += "s" }
  if ($m -ge 8) { $nav += @("a") * ($m - 7) }
  $lines = @("wait_window 60", "sleep 35", "press return 300", "sleep 6", "press space 300", "sleep 6",
             "press space 300", "sleep 6")
  foreach ($k in $nav) { $lines += "press $k 90"; $lines += "sleep 1" }
  $lines += @("shot select", "press space 300", "sleep 20", "shot l020", "press space 300", "sleep 25",
              "shot l045", "sleep 25", "shot l070", "press l 300", "sleep 3", "hold q", "sleep 3", "release q",
              "sleep 1", "shot l078", "hold e", "sleep 2", "release e", "sleep 2", "shot l082", "press l 300",
              "sleep 15", "shot l100", "hold d", "sleep 2", "release d", "sleep 10", "shot l115")
  $lines | Set-Content -Encoding ascii "$dir/script.txt"
  # Same start every run: the Map 3 save backup (the cheat unlocks the rest as it loads).
  $live = "$PSScriptRoot/../out/build/win-amd64/Release/user/58410A91/profile"
  if (Test-Path $live) { Remove-Item -Recurse -Force $live }
  Copy-Item -Recurse "$PSScriptRoot/../runs/user-map3-profile/profile" $live
  $env:FROMDUST_FPS_LOG = (Resolve-Path $dir).Path + "\fps.txt"
  & "$PSScriptRoot/../run.ps1" $name "$dir/script.txt" "--fromdust.unlock_all_levels=true" | Out-Null
  "map $m done"
}
