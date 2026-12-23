@echo off
rem Builds a PreVGA driver for Windows 95, 98 and ME with Open Watcom 2.
rem   set WATCOM=folder of Open Watcom, then: build_win9x.cmd [ega|sega|tga|pcp|cga|herc|mda]
rem A second argument "log" makes a test build that writes C:\PREVGA.LOG.
setlocal
if "%WATCOM%"=="" echo Set WATCOM to the folder of Open Watcom first.& exit /b 1
set CARD=%1
if "%CARD%"=="" set CARD=ega
set KIND=
if /i %CARD%==ega  set KIND=planar& set DEF=UNIEGA
if /i %CARD%==sega set KIND=planar& set DEF=UNISEGA
if /i %CARD%==cga  set KIND=mono& set DEF=UNICGA
if /i %CARD%==herc set KIND=mono& set DEF=UNIHERC
if /i %CARD%==mda  set KIND=mono& set DEF=UNIMDA
if /i %CARD%==pcp  set KIND=4color& set DEF=UNIPCP
if /i %CARD%==tga  set KIND=4color& set DEF=UNITGA
if "%KIND%"=="" echo Unknown card %CARD%.& exit /b 1
set NAME=uni%CARD%
set BIN=%WATCOM%\binnt64
if not exist "%BIN%\wcc.exe" set BIN=%WATCOM%\binnt
set SRC=%~dp0src\win9x
set OBJ=%~dp0obj9x\%NAME%
set OUT=%~dp0out\prevga\win9x
set LOG=
if /i "%2"=="log" set LOG=-dPVLOG& set OBJ=%~dp0obj9x\%NAME%_log& set OUT=%~dp0obj9x\%NAME%_log\out
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%OUT%" mkdir "%OUT%"
set WIDTH=640
if /i %CARD%==herc set WIDTH=720
set PLANAR=
if /i %CARD%==mda set PLANAR=-dUNIMDA
if %KIND%==planar set PLANAR=-dUNI_PLANAR
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\win9x\make-files.ps1" -Kind %KIND% -Out "%OBJ%" || exit /b 1
set PATH=%BIN%;%PATH%
set INCLUDE=%WATCOM%\h\win;%WATCOM%\h
set CC="%BIN%\wcc" -q -wx -we -ms -3 -ox -s -zu -zls -zW -bt=windows -d%DEF% %LOG% -wcd=303 -wcd=202
pushd "%OBJ%"
%CC% -fo=driver.obj "%SRC%\driver.c" || goto fail
%CC% -fo=card.obj "%SRC%\card.c" || goto fail
%CC% -fo=screen.obj "%SRC%\screen.c" || goto fail
"%BIN%\wasm" -q -dSCR_CX=%WIDTH% %PLANAR% -fo=draw.obj "%SRC%\draw.asm" || goto fail
"%BIN%\wasm" -q -fo=tables.obj tables.asm || goto fail
copy /y "%SRC%\prevga.rc" . >nul
copy /y "%SRC%\prevga.lnk" . >nul
rem The colors of DOS programs in a window: the same file for every card.
"%BIN%\wasm" -q -fo=vxd.obj "%SRC%\vxd.asm" || goto fail
copy /y "%SRC%\vxd.lnk" . >nul
"%BIN%\wlink" @vxd.lnk || goto fail
"%BIN%\wrc" -q -r -bt=windows -fo=prevga.res prevga.rc || goto fail
"%BIN%\wlink" option quiet name %NAME%.drv libpath "%WATCOM%\lib286\win" libpath "%WATCOM%\lib286" @prevga.lnk || goto fail
"%BIN%\wrc" -q -bt=windows prevga.res %NAME%.drv || goto fail
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\win9x\set-version.ps1" -File "%OBJ%\%NAME%.drv" || goto fail
copy /y %NAME%.drv "%OUT%" >nul || goto fail
copy /y prevga.vxd "%OUT%" >nul || goto fail
popd
echo built %NAME%.drv
exit /b 0
:fail
popd
echo FAILED %NAME%
exit /b 1
