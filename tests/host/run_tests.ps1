# Builds and runs the host-side tests in this directory.
# The library logic is compiled natively against the small stubs in stubs/ (ESP8266) and
# esp32_stubs/ (ESP32), so bugs/races/reentrancy can be checked without the ESP toolchains.
#
# Usage:  powershell -ExecutionPolicy Bypass -File tests\host\run_tests.ps1
#        (uses g++ when available, otherwise the MSVC build tools found by vswhere / vcvars64.bat)

param(
  [switch] $KeepBuild
)

$ErrorActionPreference = 'Stop'

$testDir   = $PSScriptRoot
$repoRoot  = Split-Path -Parent (Split-Path -Parent $testDir)
$srcDir    = Join-Path $repoRoot 'src'
$buildDir  = Join-Path $env:TEMP 'esp8266timerinterrupt_host_tests'

if (Test-Path $buildDir)
{
  Remove-Item -Recurse -Force $buildDir
}

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

$tests = @(
  @{ Name = 'test_driver';          Stubs = 'stubs';       Define = 'ESP8266'; Sources = @('test_driver.cpp') },
  @{ Name = 'test_isr_timer';       Stubs = 'stubs';       Define = 'ESP8266'; Sources = @('test_isr_timer.cpp') },
  @{ Name = 'test_multi_tu';        Stubs = 'stubs';       Define = 'ESP8266'; Sources = @('test_multi_tu_main.cpp', 'test_multi_tu_other.cpp') },
  @{ Name = 'test_esp32_timer';     Stubs = 'esp32_stubs'; Define = 'ESP32';   Sources = @('test_esp32_timer.cpp') },
  @{ Name = 'test_esp32_isr_timer'; Stubs = 'esp32_stubs'; Define = 'ESP32';   Sources = @('test_esp32_isr_timer.cpp') },
  @{ Name = 'test_esp32_multi_tu';  Stubs = 'esp32_stubs'; Define = 'ESP32';   Sources = @('test_esp32_multi_tu_main.cpp', 'test_esp32_multi_tu_other.cpp') }
)

$failed = 0
$gxx = Get-Command g++ -ErrorAction SilentlyContinue

if ($gxx)
{
  foreach ($t in $tests)
  {
    $stubDir = Join-Path $testDir $t.Stubs
    $exe     = Join-Path $buildDir ($t.Name + '.exe')

    $gxxSources = @($t.Sources | ForEach-Object { Join-Path $testDir $_ })

    Write-Host "== Building $($t.Name) (g++) =="
    & $gxx.Source -std=c++17 -Wall -Wno-unused-variable -I $stubDir -I $srcDir "-D$($t.Define)" -DARDUINO=10819 `
      $gxxSources -o $exe

    if ($LASTEXITCODE -ne 0)
    {
      Write-Host "BUILD FAILED: $($t.Name)"
      $failed++
      continue
    }

    & $exe
    if ($LASTEXITCODE -ne 0)
    {
      $failed++
    }
  }
}
else
{
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  $vsPath  = $null

  if (Test-Path $vswhere)
  {
    $vsPath = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
  }

  if (-not $vsPath)
  {
    $candidates = @(
      (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\Community'),
      (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\Professional'),
      (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\Enterprise'),
      (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\2019\Community'),
      (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\2019\Professional')
    )

    foreach ($c in $candidates)
    {
      if (Test-Path (Join-Path $c 'VC\Auxiliary\Build\vcvars64.bat'))
      {
        $vsPath = $c
        break
      }
    }
  }

  $vcvars = if ($vsPath) { Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat' } else { $null }

  if (-not $vcvars -or -not (Test-Path $vcvars))
  {
    Write-Error 'No C++ compiler found. Install g++ or the Visual Studio C++ build tools.'
  }

  foreach ($t in $tests)
  {
    $stubDir = Join-Path $testDir $t.Stubs
    $objDir  = Join-Path $buildDir $t.Name
    $exe     = Join-Path $buildDir ($t.Name + '.exe')
    $bat     = Join-Path $buildDir ($t.Name + '.bat')
    $srcList = (@($t.Sources) | ForEach-Object { '"' + (Join-Path $testDir $_) + '"' }) -join ' '

    New-Item -ItemType Directory -Force -Path $objDir | Out-Null

    $batContent = @"
@echo off
call "$vcvars" >nul
cl /nologo /EHsc /std:c++23 /W3 /I"$stubDir" /I"$srcDir" /DARDUINO=10819 /D$($t.Define) /Fo"$objDir\\" /Fe"$exe" $srcList
"@

    Set-Content -Path $bat -Value $batContent -Encoding ASCII

    Write-Host "== Building $($t.Name) (MSVC) =="
    & $env:ComSpec /c $bat

    if ($LASTEXITCODE -ne 0)
    {
      Write-Host "BUILD FAILED: $($t.Name)"
      $failed++
      continue
    }

    & $exe
    if ($LASTEXITCODE -ne 0)
    {
      $failed++
    }
  }
}

if (-not $KeepBuild)
{
  Remove-Item -Recurse -Force $buildDir -ErrorAction SilentlyContinue
}

if ($failed -gt 0)
{
  Write-Host "`n$failed test binary(ies) failed"
  exit 1
}

Write-Host "`nAll host tests passed"
exit 0
