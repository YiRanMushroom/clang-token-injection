# Smoke test of an unpacked Windows package (see build-win.sh) on Windows.
#
#   smoke-win.ps1 -Prefix <unpacked package> -Tests <copy of clang/test> [-List <file>]
#                 [-Example <dir>] [-Known <file>]
#
# -Known: tests (same format as the list) whose failure is a known stale expectation, the compiler's behavior
# checked right by hand (main 2026-12-17: such a failure neither blocks nor re-cuts a tag). They still run; a
# failure is reported as KNOWN and does not fail the run; a pass is reported, so the entry can be dropped.
#
# First builds the CMake example of native code (default: ../example next to this script, if it
# is there: a program whose module geo has a native version) with the package's lib/cmake/gcpp,
# cmake and ninja, and checks that it prints 12: for x86_64-pc-windows-msvc when Visual Studio is
# installed, and for mingw (the native builds are made for the same target).
# Then builds a program that does `import std;` with CMAKE_CXX_MODULE_STD for mingw
# (not x86_64-pc-windows-msvc: CMake's import std for Clang supports libc++ only).
#
# Runs the lit tests named in the list file (paths relative to clang/test, one per line, '#'
# comments) with the packaged compiler. Only these RUN forms are understood, joined with '&&':
# %clang / %clangxx command lines, running the program (%t), 'not <command>', 'rm -rf <path>',
# 'split-file %s <dir>', 'mkdir -p <dir>', 'cd <dir>' and 'ls <dir> | count <n>'; %pluginext is '.dll'. A test
# using anything else is reported as SKIP. XFAIL tests are expected to fail.
param(
  [Parameter(Mandatory = $true)][string]$Prefix,
  [Parameter(Mandatory = $true)][string]$Tests,
  [string]$List,
  [string]$Example,
  [string]$Known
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
      # mkdir -p, then cd: the repeated -fexperimental-macro-support RUN lines start with
      # 'mkdir -p %t.d && cd %t.d/../..' (TEST-3A-P-COVERAGE); %t may be quoted inside the path ("...exe".d)
      elseif ($c -match '^mkdir -p (.+)$') { $steps += @{ Kind = 'mkdir'; Arg = $Matches[1] -replace '"', '' } }
      elseif ($c -match '^cd (.+)$') { $steps += @{ Kind = 'cd'; Arg = $Matches[1] -replace '"', '' } }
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
      'mkdir' { New-Item -ItemType Directory -Force (Get-FullPath $s.Arg $cwd) | Out-Null }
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
             $lines = $script:lastOut -split "`n"
             # A compiler crash: its head (the assertion, the first frames)
             # too, which the tail would cut off.
             $crash = [array]::FindIndex([string[]]$lines, [Predicate[string]]{
               param($l) $l -match 'Assertion .* failed|UNREACHABLE executed|^PLEASE submit a bug report|^Stack dump:' })
             if ($crash -ge 0 -and $crash -lt $lines.Count - 40) {
               Write-Host ($lines | Select-Object -Skip $crash -First 30 | Out-String)
               Write-Host '...'
             }
             Write-Host ($lines | Select-Object -Last 40 | Out-String) }
  }
  Write-Host "$res`t$rel"
}

# The CMake example, with the installed gcpp package (CMAKE_PREFIX_PATH).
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
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
# Which CMake the CMake tests use (their behaviour changes with CMake releases).
$cmakeVersion = (Invoke-Cmd 'cmake --version' $work).Out -split "`n" | Select-Object -First 1
Write-Host "using $cmakeVersion"
# The example's other project shapes (example/check-matrix.sh has the Linux ones): geo as a
# shared library whose native code imports gtl.tokens (an imported library's module), and geo
# as an object library with mathc static.
$shapes = @(
  @{ Name = 'shared-gtl'; Args = '-DGCPP_EX_GEO=SHARED -DGCPP_EX_IMPORT_GTL=ON' },
  @{ Name = 'object-static'; Args = '-DGCPP_EX_GEO=OBJECT -DGCPP_EX_MATHC=STATIC' })
if (Test-Path (Join-Path $Example 'CMakeLists.txt')) {
  if ((Test-Path $vswhere) -and (& $vswhere -products * -prerelease -latest -property installationPath)) {
    $script:lastOut = Test-Example 'example-msvc' '-DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc'
    Add-Result 'cmake example: program and native code for x86_64-pc-windows-msvc' $(if ($script:lastOut) { 'FAIL' } else { 'PASS' })
    foreach ($s in $shapes) {
      $script:lastOut = Test-Example "example-msvc-$($s.Name)" "-DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc $($s.Args)"
      Add-Result "cmake example ($($s.Name)) for x86_64-pc-windows-msvc" $(if ($script:lastOut) { 'FAIL' } else { 'PASS' })
    }
    # geo's native code imports std: the MSVC STL's std.ixx, compiled for the native machine by
    # the plan step (the program does not import std: CMake's import std is libc++ only).
    $script:lastOut = Test-Example 'example-msvc-native-std' '-DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc -DCMAKE_CXX_FLAGS=-DGEO_IMPORT_STD'
    Add-Result 'cmake example: native code imports std for x86_64-pc-windows-msvc' $(if ($script:lastOut) { 'FAIL' } else { 'PASS' })
  }
  $script:lastOut = Test-Example 'example-mingw' ''
  Add-Result 'cmake example: program and native code for mingw' $(if ($script:lastOut) { 'FAIL' } else { 'PASS' })
  foreach ($s in $shapes) {
    $script:lastOut = Test-Example "example-mingw-$($s.Name)" $s.Args
    Add-Result "cmake example ($($s.Name)) for mingw" $(if ($script:lastOut) { 'FAIL' } else { 'PASS' })
  }
  # mathc built elsewhere as a package gives it, a SHARED IMPORTED target: the DLL in bin, its
  # import library in lib (4.6: the compiler finds the DLL by IMPORTED_LOCATION's directory).
  $mbin = Join-Path $work 'mathc-bin'
  $mlib = Join-Path $work 'mathc-lib'
  New-Item -ItemType Directory -Force $mbin, $mlib | Out-Null
  $cxx = (Join-Path $bin 'clang++.exe') -replace '\\', '/'
  $dll = (Join-Path $mbin 'mathc.dll') -replace '\\', '/'
  $imp = (Join-Path $mlib 'libmathc.dll.a') -replace '\\', '/'
  $r = Invoke-Cmd "`"$cxx`" -shared `"$Example/mathc/mathc.cpp`" -o `"$dll`" -Wl,--out-implib,`"$imp`"" $work
  $script:lastOut = if ($r.Code -ne 0) { $r.Out } else {
    Test-Example 'example-mingw-mathc-shared-imported' "-DGCPP_EX_MATHC=SHARED_IMPORTED -DGCPP_EX_MATHC_FILE=`"$dll`" -DGCPP_EX_MATHC_IMPLIB=`"$imp`"" }
  Add-Result 'cmake example (mathc SHARED IMPORTED, DLL apart from its import library) for mingw' $(if ($script:lastOut) { 'FAIL' } else { 'PASS' })
}

# `import std;` with CMake (CMAKE_CXX_MODULE_STD), for mingw: the package's libc++.modules.json
# and the std module sources it names. The experimental gate of CMake's import std support
# changes with CMake releases: each known value is tried. Needs CMake 3.30 or later, else SKIP.
$stdGates = @('0e5b6991-d74f-4b3d-a41c-cf096e0b2508', 'd0edc3af-4c50-42ea-a356-e2862fe7a444',
              '451f2fe2-a8a2-47c3-bc32-94786d8fc91b')
function Test-ImportStd([string]$name, [string]$extra) {
  $src = Join-Path $work "$name-src"
  New-Item -ItemType Directory -Force $src | Out-Null
  [IO.File]::WriteAllText((Join-Path $src 'CMakeLists.txt'), @"
cmake_minimum_required(VERSION 3.30)
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "`${GATE}")
project(import_std LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_MODULE_STD ON)
add_executable(hello main.cpp)
"@)
  [IO.File]::WriteAllText((Join-Path $src 'main.cpp'), "import std;`nint main() { std::println(`"hello {}`", std::vector{1, 2, 3}.size()); }`n")
  $cxx = (Join-Path $bin 'clang++.exe') -replace '\\', '/'
  $last = ''
  foreach ($g in $stdGates) {
    $b = Join-Path $work "$name-$($g.Substring(0, 8))"
    $r = Invoke-Cmd "cmake -G Ninja -DCMAKE_CXX_COMPILER=`"$cxx`" -DGATE=$g $extra -S `"$src`" -B `"$b`"" $work
    if ($r.Code -ne 0) { $last = $r.Out; continue }
    $r = Invoke-Cmd "cmake --build `"$b`"" $work
    if ($r.Code -ne 0) { return @('FAIL', $r.Out) }
    $r = Invoke-Cmd "`"$b\hello.exe`"" $work
    if ($r.Code -ne 0 -or $r.Out.Trim() -ne 'hello 3') { return @('FAIL', "hello.exe printed '$($r.Out)', expected 'hello 3'") }
    return @('PASS', '')
  }
  return @('NOCONFIG', $last)
}
$cmakeVersion = [version]((& cmake --version | Select-Object -First 1) -replace '^cmake version (\d+\.\d+\.\d+).*$', '$1')
if ($cmakeVersion -ge [version]'3.30') {
  $res = Test-ImportStd 'std-mingw' ''
  $script:lastOut = $res[1]
  Add-Result 'cmake import std (CMAKE_CXX_MODULE_STD) for mingw' $(if ($res[0] -eq 'PASS') { 'PASS' } else { 'FAIL' })
  # x86_64-pc-windows-msvc: CMake's import std for Clang supports libc++ only, not MSVC's std
  # modules (and CMake 3.31 detects the standard library without the target, so it would take
  # the mingw libc++ modules for it).
  Add-Result 'cmake import std for x86_64-pc-windows-msvc (CMake supports only libc++ with Clang)' 'SKIP'
} else {
  Add-Result "cmake import std (CMake $cmakeVersion; needs 3.30)" 'SKIP'
}

$knownSet = @{}; $knownFailed = @(); $knownPassed = @()
if ($Known -and (Test-Path $Known)) {
  foreach ($k in Get-Content $Known) { $k = ($k -replace '#.*$', '').Trim(); if ($k) { $knownSet[$k] = $true } }
}
foreach ($rel in Get-Content $List) {
  $rel = ($rel -replace '#.*$', '').Trim()
  if (-not $rel) { continue }
  $res = Test-One $rel
  if ($knownSet.ContainsKey($rel)) {
    if ($res -eq 'FAIL') { Write-Host "KNOWN`t$rel (known stale expectation: $Known)"; $knownFailed += $rel; continue }
    if ($res -eq 'PASS') { $knownPassed += $rel }
  }
  Add-Result $rel $res
}

Write-Host "`npassed $pass, failed $fail, xfail $xfail, skipped $skip, known $($knownFailed.Count)"
if ($knownFailed) { Write-Host "known stale (not counted as failures):"; $knownFailed | ForEach-Object { Write-Host "  $_" } }
if ($knownPassed) { Write-Host "listed as known but passed (drop from ${Known}):"; $knownPassed | ForEach-Object { Write-Host "  $_" } }
if ($failed) { Write-Host "failed:"; $failed | ForEach-Object { Write-Host "  $_" } }
if (Test-Path $work) { [IO.Directory]::Delete($work, $true) }
exit ([int]($fail -ne 0))
