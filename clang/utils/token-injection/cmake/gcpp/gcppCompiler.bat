@echo off
rem gcppCompiler.bat <VERSION> <stamp>: the gcpp CMake package's compiler
rem stamp for a package with a VERSION file (see gcppCompiler.cmake). Only
rem commands of cmd itself: it costs no process but the cmd.exe the build
rem runs every custom command in. The stamp is written when its first line
rem is not the first line of VERSION. setlocal keeps the variables out of
rem the build's environment; with delayed expansion a '"' or another special
rem character in either line cannot break the comparison.
setlocal EnableDelayedExpansion
set "gcpp_new="
set /p gcpp_new=<"%~1"
set "gcpp_old="
if exist "%~2" set /p gcpp_old=<"%~2"
if not "!gcpp_new!"=="!gcpp_old!" type "%~1" > "%~2"
