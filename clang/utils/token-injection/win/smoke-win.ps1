# Smoke test of an unpacked Windows package (see build-win.sh) on Windows.
#
#   smoke-win.ps1 -Prefix <unpacked package> -Tests <copy of clang/test> [-List <file>]
#                 [-Example <dir>]
#
# First builds the CMake example of native code (default: ../example next to this script, if it
# is there: a program and its native project) with the package's lib/cmake/gcpp, cmake and
# ninja, and checks that it prints 12: with the program and the native code (preset default) for
# x86_64-pc-windows-msvc when Visual Studio is installed, and with both for mingw (preset mingw).
#
# Runs the lit tests named in the list file (paths relative to clang/test, one per line, '#'
# comments) with the packaged compiler. Only these RUN forms are understood, joined with '&&':
# %clang / %clangxx command lines, running the program (%t), 'not <command>', 'rm -rf <path>',
# 'split-file %s <dir>', 'cd <dir>' and 'ls <dir> | count <n>'; %pluginext is '.dll'. A test
# using anything else is reported as SKIP. XFAIL tests are expected to fail.
param(
  [Parameter(Mandatory = $true)][string]$Prefix,
  [Parameter(Mandatory = $true)][string]$Tests,
  [string]$List,
  [string]$Example
)
$ErrorActionPreference = 'Stop'
# Here, not in param(): Windows PowerShell 5.1 has no $PSScriptRoot there.
if (-not $List) { $List = Join-Path $PSScriptRoot 'smoke-tests.txt' }
if (-not $Example) { $Example = Join-Path $PSScriptRoot '..\example' }
$bin = Join-Path (Resolve-Path $Prefix) 'bin'
$Tests = (Resolve-Path $Tests).Path
$work = Join-Path ([IO.Path]::GetTempPath()) "ti-smoke-$PID"
New-Item -ItemType Directory -Force $work | Out-Null
$env:PATH = "$bin;$env:PATH"      # libc++.dll / libunwind.dll for the test programs
$pass = 0; $fail = 0; $skip = 0; $xfail = 0; $failed = @()

function Get-RunLines([string]$file) {
  $runs = @(); $cur = ''
  foreach ($l in Get-Content $file) {
    if ($l -match '^\s*//\s*RUN:\s?(.*)$') {
      $t = $Matches[1]
      if ($t.TrimEnd().EndsWith('\')) { $cur += $t.TrimEnd().TrimEnd('\') + ' ' }
      else { $runs += ($cur + $t); $cur = '' }
    }
  }
  return $runs
}

# split-file: each '//--- name' line starts the file 'name' in $dir.
function Split-LitFile([string]$file, [string]$dir) {
  New-Item -ItemType Directory -Force $dir | Out-Null
  $name = $null; $lines = New-Object System.Collections.Generic.List[string]
  foreach ($l in [IO.File]::ReadAllLines($file)) {
    if ($l -match '^//--- (\S+)\s*$') {
      if ($name) { Write-SplitPart $dir $name $lines }
      $name = $Matches[1]; $lines.Clear()
    } elseif ($name) { $lines.Add($l) }
  }
  if ($name) { Write-SplitPart $dir $name $lines }
}

function Write-SplitPart([string]$dir, [string]$name, $lines) {
  $p = Join-Path $dir $name
  New-Item -ItemType Directory -Force (Split-Path $p) | Out-Null
  [IO.File]::WriteAllText($p, (($lines -join "`n") + "`n"))
}

function Invoke-Cmd([string]$line, [string]$cwd) {
  $out = & cmd /c "cd /d `"$cwd`" && $line 2>&1"
  return @{ Code = $LASTEXITCODE; Out = ($out -join "`n") }
}

function Get-FullPath([string]$p, [string]$cwd) {
  if ([IO.Path]::IsPathRooted($p)) { return $p }
  return (Join-Path $cwd $p)
}

function Test-One([string]$rel) {
  $file = Join-Path $Tests $rel
  $dir = Split-Path $file
  $name = [IO.Path]::GetFileNameWithoutExtension($file) -replace '[^A-Za-z0-9_-]', '_'
  $text = Get-Content -Raw $file
  $isXfail = $text -match '(?m)^\s*//\s*XFAIL:\s*\*'
  # %t: a directory for a test that splits itself, else the program.
  $split = $text -match '(?m)^\s*//\s*RUN:.*\bsplit-file\b'
  $t = if ($split) { Join-Path $work $name } else { Join-Path $work "$name.exe" }
  $steps = @()
  foreach ($r in Get-RunLines $file) {
    foreach ($seg in ($r -split '\s&&\s')) {
      $c = $seg.Trim()
      $c = $c -replace '%\{cxx-stdlib-run\}', '' -replace '%\{cxx-stdlib\}', ''
      $c = $c -replace '%pluginext', '.dll'
      if ($c -match '%clang_cc1|FileCheck|%\{') { return 'SKIP' }
      $c = $c -replace '%clangxx', "`"$bin\clang++.exe`"" -replace '%clang', "`"$bin\clang.exe`""
      $c = $c -replace '%s', "`"$file`"" -replace '%S', "`"$dir`""
      if ($split) { $c = $c -replace '%t', $t } else { $c = $c -replace '%t', "`"$t`"" }
      if ($c -match '^rm -rf (.+)$') { $steps += @{ Kind = 'rm'; Arg = $Matches[1].Trim('"') } }
      elseif ($c -match '^split-file "?([^"]+)"? (.+)$') { $steps += @{ Kind = 'split'; Arg = $Matches[1]; Dir = $Matches[2].Trim('"') } }
      elseif ($c -match '^cd (.+)$') { $steps += @{ Kind = 'cd'; Arg = $Matches[1].Trim('"') } }
      elseif ($c -match '^ls (.+?) \| count (\d+)$') { $steps += @{ Kind = 'count'; Arg = $Matches[1].Trim('"'); N = [int]$Matches[2] } }
      elseif ($c -match '\||\brm\b|split-file') { return 'SKIP' }
      elseif ($c -match '^not (.+)$') { $steps += @{ Kind = 'not'; Arg = $Matches[1] } }
      else { $steps += @{ Kind = 'cmd'; Arg = $c } }
    }
  }
  if ($steps.Count -eq 0) { return 'SKIP' }
  $cwd = $work
  foreach ($s in $steps) {
    $ok = $true; $why = ''
    switch ($s.Kind) {
      'rm' {
        $p = Get-FullPath $s.Arg $cwd
        # Only what this script made under its own work directory.
        if ($p.StartsWith($work) -and (Test-Path $p)) { [IO.Directory]::Delete($p, $true) }
      }
      'split' { Split-LitFile $s.Arg (Get-FullPath $s.Dir $cwd) }
      'cd' { $cwd = Get-FullPath $s.Arg $cwd }
      'count' {
        $p = Get-FullPath $s.Arg $cwd
        $names = @(Get-ChildItem -Force $p -ErrorAction SilentlyContinue | ForEach-Object Name)
        if ($names.Count -ne $s.N) { $ok = $false; $why = "ls $($s.Arg): $($names.Count) entries, expected $($s.N)`n" + ($names -join "`n") }
      }
      'not' { $r = Invoke-Cmd $s.Arg $cwd; if ($r.Code -eq 0) { $ok = $false; $why = "$($s.Arg)`nunexpectedly succeeded`n$($r.Out)" } }
      'cmd' { $r = Invoke-Cmd $s.Arg $cwd; if ($r.Code -ne 0) { $ok = $false; $why = "$($s.Arg)`n$($r.Out)" } }
    }
    if (-not $ok) {
      if ($isXfail) { return 'XFAIL' }
      $script:lastOut = $why
      return 'FAIL'
    }
  }
  if ($isXfail) { $script:lastOut = 'unexpectedly passed'; return 'FAIL' }
  return 'PASS'
}

function Add-Result([string]$rel, [string]$res) {
  switch ($res) {
    'PASS' { $script:pass++ } 'SKIP' { $script:skip++ } 'XFAIL' { $script:xfail++ }
    'FAIL' { $script:fail++; $script:failed += $rel
             Write-Host ($script:lastOut -split "`n" | Select-Object -First 30 | Out-String) }
  }
  Write-Host "$res`t$rel"
}

# The CMake example, with the installed gcpp package (CMAKE_PREFIX_PATH; the native project gets
# it as gcpp_DIR). Its native preset finds clang++ on the PATH: this package's bin.
function Test-Example([string]$name, [string]$extra) {
  $pfx = (Resolve-Path $Prefix).Path
  $b = Join-Path $work $name
  if (-not (Test-Path (Join-Path $pfx 'lib\cmake\gcpp\gcppConfig.cmake'))) { return "missing $pfx\lib\cmake\gcpp\gcppConfig.cmake" }
  $cxx = (Join-Path $bin 'clang++.exe') -replace '\\', '/'
  $r = Invoke-Cmd "cmake -G Ninja -DCMAKE_CXX_COMPILER=`"$cxx`" -DCMAKE_PREFIX_PATH=`"$($pfx -replace '\\', '/')`" $extra -S `"$Example`" -B `"$b`" && cmake --build `"$b`"" $work
  if ($r.Code -ne 0) { return $r.Out }
  $r = Invoke-Cmd "`"$b\app.exe`"" $work
  if ($r.Code -ne 0 -or $r.Out.Trim() -ne '12') { return "app.exe printed '$($r.Out)', expected 12" }
  return ''
}
if (Test-Path (Join-Path $Example 'CMakeLists.txt')) {
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  if ((Test-Path $vswhere) -and (& $vswhere -products * -prerelease -latest -property installationPath)) {
    $script:lastOut = Test-Example 'example-msvc' '-DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc -DNATIVE_PRESET=default'
    Add-Result 'cmake example: program and native code for x86_64-pc-windows-msvc (preset default)' $(if ($script:lastOut) { 'FAIL' } else { 'PASS' })
  }
  $script:lastOut = Test-Example 'example-mingw' '-DNATIVE_PRESET=mingw'
  Add-Result 'cmake example: program and native code for mingw (preset mingw)' $(if ($script:lastOut) { 'FAIL' } else { 'PASS' })
}

foreach ($rel in Get-Content $List) {
  $rel = ($rel -replace '#.*$', '').Trim()
  if ($rel) { Add-Result $rel (Test-One $rel) }
}

Write-Host "`npassed $pass, failed $fail, xfail $xfail, skipped $skip"
if ($failed) { Write-Host "failed:"; $failed | ForEach-Object { Write-Host "  $_" } }
if (Test-Path $work) { [IO.Directory]::Delete($work, $true) }
exit ([int]($fail -ne 0))
