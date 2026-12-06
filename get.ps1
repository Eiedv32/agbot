# agbot installer for Windows - by Arsakia Gems Team (creator: GodMoor)
# Usage (PowerShell): irm https://raw.githubusercontent.com/Eiedv32/agbot/main/get.ps1 | iex
$repo = "Eiedv32/agbot"
$dir = Join-Path $env:USERPROFILE "agbot"
$arch = switch ($env:PROCESSOR_ARCHITECTURE) { "AMD64" { "x86_64" } "ARM64" { "arm64" } "x86" { "x86" } default { "x86_64" } }
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$exe = Join-Path $dir "agbot.exe"
Write-Host "Downloading agbot-windows-$arch.exe ..."
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$ProgressPreference = "SilentlyContinue"
try { Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/$repo/releases/latest/download/agbot-windows-$arch.exe" -OutFile "$exe.new" }
catch { Write-Host "Download failed. Is the repo public and is there a release?"; return }
Move-Item -Force "$exe.new" $exe
$conf = Join-Path $dir "agbot.conf"
if (-not (Test-Path $conf)) {
  function Ask($q, $d) { $v = Read-Host "$q [$d]"; if ($v) { $v } else { $d } }
  Write-Host "`n--- Setup ---"
  $s = Read-Host "Server IP"
  $p = Ask "Port" "7777"
  $u = Read-Host "Username"
  $sec = Read-Host "Password" -AsSecureString
  $w = [Runtime.InteropServices.Marshal]::PtrToStringAuto([Runtime.InteropServices.Marshal]::SecureStringToBSTR($sec))
  $h1 = Ask "Start hour (0-23)" "0"
  $h2 = Ask "End hour (0-24)" "10"
  $o = Ask "UTC offset in minutes (Iran=210)" "210"
  $text = "server = $s`r`nport = $p`r`nusername = $u`r`npassword = $w`r`nclass_id = 19`r`nstart_hour = $h1`r`nend_hour = $h2`r`nutc_offset_minutes = $o`r`nmax_backoff = 300`r`nlog_port = 7788`r`n"
  [IO.File]::WriteAllText($conf, $text)
}
Write-Host "`nInstalled in $dir"
Write-Host "Live log from another window:  & `"$exe`" --watch `"$conf`""
Set-Location $dir
& $exe $conf -f
