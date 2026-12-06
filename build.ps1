param([string]$Out = '', [string]$VcVars = 'C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$game = Get-Content "$root\src\Game.cs" -Raw -Encoding UTF8
function Const($name) { if ($game -match "$name=`"([^`"]+)`"") { return $Matches[1] } throw "Game.cs: $name not found" }
$app = Const 'AppId'; $dll = Const 'BridgeDll'; $pipe = Const 'Pipe'; $letter = Const 'IconLetter'
if ($game -notmatch 'Accent=Color\.FromArgb\((\d+),(\d+),(\d+)\)') { throw 'Game.cs: Accent not found' }
$rgb = $Matches[1], $Matches[2], $Matches[3]
$cpp = Get-Content "$root\bridge\Game.cpp" -Raw -Encoding UTF8
if ($cpp -notmatch "BRIDGE_PIPE = L`"$pipe`"") { throw "bridge/Game.cpp: BRIDGE_PIPE must be L`"$pipe`" (same as Game.Pipe)" }
# Version independence: resolve by name/signature, do not lock the build, give searched features a probe.
if ($game -notmatch 'BuildIndependent\s*=\s*true') { Write-Warning 'Game.cs: BuildIndependent=true is missing - any game patch will block the whole trainer' }
$rva = [regex]::Matches($cpp, '(Base\(\)|A\()\s*\+?\s*0x[0-9A-Fa-f]{4,}')
if ($rva.Count -gt 0) { Write-Warning ("bridge/Game.cpp: hard-coded RVA ({0}) - resolve by name or core::ScanUnique and check it in probe" -f (($rva | ForEach-Object Value | Select-Object -Unique) -join ', ')) }
$cheatKeys = [regex]::Matches($game, 'new Cheat\("([^"]+)"') | ForEach-Object { $_.Groups[1].Value }
$bridgeKeys = [regex]::Matches($cpp, 'AddFeature\("([^"]+)"') | ForEach-Object { $_.Groups[1].Value }
if ($bridgeKeys.Count -gt 0) {
  $missing = $cheatKeys | Where-Object { $bridgeKeys -notcontains $_ }
  if ($missing) { Write-Warning ("bridge/Game.cpp: no AddFeature for " + ($missing -join ', ')) }
}
if ($cpp -match 'core::Scan\(' ) { Write-Warning 'bridge/Game.cpp: core::Scan takes the first match - use core::ScanUnique with fallback patterns' }
if (-not $Out) { $Out = Join-Path $root "dist\$app.exe" }
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$assets = Join-Path $root 'assets'
New-Item -ItemType Directory -Force $assets | Out-Null

$tmp = Join-Path $env:TEMP "tkb_$app"
$tmp = [IO.Path]::GetFullPath($tmp)
$tempBoundary = [IO.Path]::GetFullPath($env:TEMP).TrimEnd('\') + '\'
if (-not $tmp.StartsWith($tempBoundary,[StringComparison]::OrdinalIgnoreCase)) { throw 'Temporary build path is outside TEMP' }
Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $tmp | Out-Null
Copy-Item "$root\bridge\*" $tmp -Recurse -Force
$cppFiles = (Get-ChildItem $tmp -Filter *.cpp | ForEach-Object { $_.Name }) -join ' '
Set-Content "$tmp\b.bat" -Encoding ASCII -Value "@call `"$VcVars`" >nul 2>nul`r`ncd /d `"$tmp`"`r`ncl /nologo /O2 /LD /EHa /std:c++17 /utf-8 /W3 $cppFiles /link /OUT:$dll user32.lib"
cmd /c "$tmp\b.bat"
if ($LASTEXITCODE -ne 0) { throw "${dll}: compilation failed" }
Copy-Item "$tmp\$dll" "$assets\$dll" -Force

if (-not (Test-Path "$assets\icon.ico") -or -not (Test-Path "$assets\icon.png")) {
  $gen = Join-Path $env:TEMP 'TrainerIconGen.exe'
  & $csc /nologo /target:exe /out:$gen /r:System.Drawing.dll "$root\src\IconGen.cs"
  if ($LASTEXITCODE -ne 0) { throw 'IconGen: compilation failed' }
  & $gen $assets $letter $rgb[0] $rgb[1] $rgb[2]
  if ($LASTEXITCODE -ne 0) { throw 'IconGen: generation failed' }
  Remove-Item $gen -ErrorAction SilentlyContinue
}

& $csc /nologo /target:winexe /platform:x64 /optimize+ "/out:$Out" "/win32icon:$assets\icon.ico" "/win32manifest:$root\src\app.manifest" `
  "/resource:$assets\icon.png,icon.png" "/resource:$assets\$dll,$dll" `
  /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll `
  "$root\src\Shell.cs" "$root\src\Link.cs" "$root\src\Game.cs" "$root\src\Bindings.cs" "$root\src\Tools.cs" "$root\src\RemoteEditor.cs"
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
Copy-Item -LiteralPath "$assets\$dll" -Destination (Join-Path (Split-Path $Out) $dll) -Force
Get-Item $Out | Select-Object Name, Length, LastWriteTime
