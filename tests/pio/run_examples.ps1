# Compiles the library examples with PlatformIO for the real ESP8266 (or ESP32) target.
# Each example is copied into a throw-away project under %TEMP% and built against this repository
# as a local library dependency, so no files are added to the repository.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tests\pio\run_examples.ps1
#   powershell -ExecutionPolicy Bypass -File tests\pio\run_examples.ps1 -Platform "espressif8266@2.6.3"
#   powershell -ExecutionPolicy Bypass -File tests\pio\run_examples.ps1 -Platform espressif32
#   powershell -ExecutionPolicy Bypass -File tests\pio\run_examples.ps1 -Example ISR_16_Timers_Array_OneShot

param(
  [string] $Platform = 'espressif8266',
  [string] $Example  = '',
  [switch] $KeepBuild
)

$ErrorActionPreference = 'Stop'

$repoRoot    = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$examplesDir = Join-Path $repoRoot 'examples'

$pio = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\platformio.exe'
if (-not (Test-Path $pio))
{
  $cmd = Get-Command pio -ErrorAction SilentlyContinue
  if ($cmd) { $pio = $cmd.Source } else { Write-Error 'PlatformIO (pio) not found' }
}

$workRoot = Join-Path $env:TEMP ("pio_examples_" + ($Platform -replace '[^A-Za-z0-9]', '_'))
if (Test-Path $workRoot) { & $env:ComSpec /c "rd /s /q `"$workRoot`"" | Out-Null }
if (Test-Path $workRoot) { $workRoot = $workRoot + '_' + (Get-Date -Format 'yyyyMMdd_HHmmss') }
New-Item -ItemType Directory -Force -Path $workRoot | Out-Null

# SimpleTimer is required by the ISR_16_Timers_Array* examples
$simpleTimerDir = Join-Path $workRoot 'SimpleTimer'
New-Item -ItemType Directory -Force -Path $simpleTimerDir | Out-Null
Invoke-WebRequest -Uri 'https://raw.githubusercontent.com/jfturcot/SimpleTimer/master/SimpleTimer.h'   -OutFile (Join-Path $simpleTimerDir 'SimpleTimer.h')   -UseBasicParsing
Invoke-WebRequest -Uri 'https://raw.githubusercontent.com/jfturcot/SimpleTimer/master/SimpleTimer.cpp' -OutFile (Join-Path $simpleTimerDir 'SimpleTimer.cpp') -UseBasicParsing

$libUri            = 'file://' + ($repoRoot -replace '\\', '/')
$simpleTimerUri    = 'file://' + ($simpleTimerDir -replace '\\', '/')
$isEsp8266Target   = ($Platform -match '8266')
$board             = if ($isEsp8266Target) { 'nodemcuv2' } else { 'esp32dev' }

$results = New-Object System.Collections.Generic.List[object]

foreach ($dir in (Get-ChildItem -Directory $examplesDir | Sort-Object Name))
{
  $name = $dir.Name
  if ($Example -and ($name -ne $Example)) { continue }

  $ino = Get-ChildItem $dir.FullName -Filter '*.ino' | Select-Object -First 1
  if (-not $ino) { continue }

  $text        = [System.IO.File]::ReadAllText($ino.FullName)
  $isEsp32     = ($text -match 'ESP32TimerInterrupt') -or ($text -match '#if !defined\(\s*ESP32\s*\)')
  $isEsp8266   = ($text -match 'ESP8266TimerInterrupt') -or ($text -match '#if !defined\(ESP8266\)')

  if ($isEsp8266Target -and $isEsp32 -and -not $isEsp8266)
  {
    Write-Host "[SKIP] $name (ESP32 example)"
    continue
  }

  if ((-not $isEsp8266Target) -and -not $isEsp32)
  {
    Write-Host "[SKIP] $name (ESP8266 example)"
    continue
  }

  $proj   = Join-Path $workRoot $name
  $srcDir = Join-Path $proj 'src'
  New-Item -ItemType Directory -Force -Path $srcDir | Out-Null

  Copy-Item $ino.FullName (Join-Path $srcDir 'main.cpp')
  Get-ChildItem $dir.FullName -File | Where-Object { $_.Extension -in '.cpp', '.c', '.h', '.hpp' } | ForEach-Object {
    Copy-Item $_.FullName $srcDir
  }

  $iniContent = @"
[env:build]
platform = $Platform
framework = arduino
board = $board
lib_deps =
    $libUri
    $simpleTimerUri
lib_ldf_mode = chain+
build_flags = -DNDEBUG
"@

  Set-Content -Path (Join-Path $proj 'platformio.ini') -Value $iniContent -Encoding ASCII

  Write-Host "[BUILD] $name ($Platform)"

  # Native stderr must not terminate the script: the exit code is checked below
  $ErrorActionPreference = 'Continue'
  $output = & $pio run -d $proj 2>&1 | ForEach-Object { $_.ToString() }
  $ok     = ($LASTEXITCODE -eq 0)
  $ErrorActionPreference = 'Stop'

  if ($ok)
  {
    $sizeLine = ($output | Select-String -Pattern 'RAM:|Flash:' | ForEach-Object { $_.Line.Trim() }) -join ' | '
    Write-Host "[ OK ] $name  $sizeLine"
  }
  else
  {
    Write-Host "[FAIL] $name"
    ($output | Select-Object -Last 40) | ForEach-Object { Write-Host "    $_" }
  }

  $results.Add([pscustomobject]@{ Example = $name; Platform = $Platform; Ok = $ok })
}

$failed = @($results | Where-Object { -not $_.Ok })
Write-Host ''
$results | Format-Table -AutoSize | Out-String | Write-Host

if (-not $KeepBuild)
{
  & $env:ComSpec /c "rd /s /q `"$workRoot`"" 2>$null | Out-Null
}

if ($results.Count -eq 0)
{
  Write-Host 'No example matched.'
  exit 1
}

if ($failed.Count -gt 0)
{
  Write-Host ("{0} example(s) failed" -f $failed.Count)
  exit 1
}

Write-Host ("All {0} example(s) built successfully" -f $results.Count)
exit 0
