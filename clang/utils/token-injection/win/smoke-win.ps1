# Smoke test of an unpacked Windows package (see build-win.sh) on Windows.
#
#   smoke-win.ps1 -Prefix <unpacked package> -Tests <copy of clang/test> [-List <file>]
#
# Runs the lit tests named in the list file (paths relative to clang/test, one per line, '#'
# comments) with the packaged compiler. Only the RUN forms of the run and -verify tests are
# understood: %clang / %clangxx command lines and running the program (%t); a test using any
# other tool is reported as SKIP. XFAIL tests are expected to fail. It also builds a native
# macro library as a .dll with the packaged compiler and calls it through std::meta::native_call
# (TokenInjection/native/call.cpp, split by its //--- markers).
param(
  [Parameter(Mandatory = $true)][string]$Prefix,
  [Parameter(Mandatory = $true)][string]$Tests,
  [string]$List = (Join-Path $PSScriptRoot 'smoke-tests.txt')
)
$ErrorActionPreference = 'Stop'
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

function Invoke-Cmd([string]$line) {
  $out = & cmd /c "$line 2>&1"
  return @{ Code = $LASTEXITCODE; Out = ($out -join "`n") }
}

function Test-One([string]$rel) {
  $file = Join-Path $Tests $rel
  $dir = Split-Path $file
  $name = [IO.Path]::GetFileNameWithoutExtension($file) -replace '[^A-Za-z0-9_-]', '_'
  $exe = Join-Path $work "$name.exe"
  $text = Get-Content -Raw $file
  $isXfail = $text -match '(?m)^\s*//\s*XFAIL:\s*\*'
  $cmds = @()
  foreach ($r in Get-RunLines $file) {
    $c = $r.Trim()
    if ($c -match '%clang_cc1|FileCheck|split-file|\||%\{(?!cxx-stdlib)|\brm\b|\bnot\b') { return 'SKIP' }
    $c = $c -replace '%\{cxx-stdlib-run\}', '' -replace '%\{cxx-stdlib\}', ''
    $c = $c -replace '%clangxx', "`"$bin\clang++.exe`"" -replace '%clang', "`"$bin\clang.exe`""
    $c = $c -replace '%s', "`"$file`"" -replace '%S', "`"$dir`"" -replace '%t', "`"$exe`""
    $cmds += $c
  }
  if ($cmds.Count -eq 0) { return 'SKIP' }
  foreach ($c in $cmds) {
    $r = Invoke-Cmd $c
    if ($r.Code -ne 0) {
      if ($isXfail) { return 'XFAIL' }
      $script:lastOut = "$c`n$($r.Out)"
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
             Write-Host ($script:lastOut -split "`n" | Select-Object -First 15 | Out-String) }
  }
  Write-Host "$res`t$rel"
}

foreach ($rel in Get-Content $List) {
  $rel = ($rel -replace '#.*$', '').Trim()
  if ($rel) { Add-Result $rel (Test-One $rel) }
}

# native_call with a .dll built by the packaged compiler.
function Test-Native {
  $src = Join-Path $Tests 'TokenInjection\native\call.cpp'
  $nd = Join-Path $work 'native'; New-Item -ItemType Directory -Force $nd | Out-Null
  $cur = $null; $parts = @{}
  foreach ($l in Get-Content $src) {
    if ($l -match '^//--- (\S+)') { $cur = $Matches[1]; $parts[$cur] = @(); continue }
    if ($cur) { $parts[$cur] += $l }
  }
  foreach ($k in $parts.Keys) { Set-Content -Path (Join-Path $nd $k) -Value $parts[$k] }
  $dll = Join-Path $nd 'call.dll'
  $r = Invoke-Cmd "`"$bin\clang++.exe`" -shared -o `"$dll`" `"$nd\lib.cpp`""
  if ($r.Code -ne 0) { $script:lastOut = $r.Out; return 'FAIL' }
  $r = Invoke-Cmd ("`"$bin\clang++.exe`" -std=c++26 -freflection -ftoken-injection " +
    "-Xclang -fnative-macro-lib=`"$dll`" -fsyntax-only -Xclang -verify " +
    "-Xclang -verify-ignore-unexpected=note `"$nd\main.cpp`"")
  if ($r.Code -ne 0) { $script:lastOut = $r.Out; return 'FAIL' }
  return 'PASS'
}
Add-Result 'native_call with a .dll (TokenInjection/native/call.cpp)' (Test-Native)

Write-Host "`npassed $pass, failed $fail, xfail $xfail, skipped $skip"
if ($failed) { Write-Host "failed:"; $failed | ForEach-Object { Write-Host "  $_" } }
Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
exit ([int]($fail -ne 0))
