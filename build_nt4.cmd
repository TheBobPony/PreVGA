@echo off
rem Build UniEGA with WDK 7.1 (XP x86 free environment), patch the PE headers
rem to version 4.0 so NT 4.0 loads them, and stage the NT 4.0 and 2000/XP disks.
setlocal
if "%WDKROOT%"=="" set WDKROOT=D:\wdk71\root\WinDDK\7600.16385.win7_wdk.100208-1538
set PROJ=%~dp0
rem Arguments, in any order: "cga" builds UniCGA, "herc" UniHerc, "mda" UniMDA,
rem "pcp" UniPCP (ColorPlus), "tga" UniTGA (Tandy), "sega" UniSEGA (SuperEGA);
rem "dual" UniDual (EGA and Hercules, only for NT 4.0); "debug" logs to VBox.log.
set DRV=uniega
set SUB=
set UNIEGA_DEBUG=
for %%A in (%*) do (
    if /i "%%A"=="debug" set UNIEGA_DEBUG=1
    if /i "%%A"=="cga" (set DRV=unicga& set SUB=\cga)
    if /i "%%A"=="herc" (set DRV=uniherc& set SUB=\herc)
    if /i "%%A"=="mda" (set DRV=unimda& set SUB=\mda)
    if /i "%%A"=="pcp" (set DRV=unipcp& set SUB=\pcp)
    if /i "%%A"=="tga" (set DRV=unitga& set SUB=\tga)
    if /i "%%A"=="sega" (set DRV=unisega& set SUB=\sega)
    if /i "%%A"=="dual" (set DRV=unidual& set SUB=\dual)
)
set OUT=%PROJ%out\prevga\nt4

rem setenv.bat breaks on a quoted root path, so WDKROOT must not contain spaces.
call %WDKROOT%\bin\setenv.bat %WDKROOT% fre x86 WXP no_oacr
if errorlevel 1 exit /b 1

cd /d "%PROJ%src\miniport%SUB%"
set UNIEGA_NT4=1
build -cwgZ
if errorlevel 1 exit /b 1
set UNIEGA_NT4=
cd /d "%PROJ%src\display%SUB%"
build -cwgZ
if errorlevel 1 exit /b 1
if not exist "%PROJ%src\miniport%SUB%\obj%BUILD_ALT_DIR%\i386\%DRV%.sys" (echo miniport build failed & exit /b 1)
if not exist "%PROJ%src\display%SUB%\obj%BUILD_ALT_DIR%\i386\%DRV%.dll" (echo display build failed & exit /b 1)

if not exist "%OUT%" mkdir "%OUT%"
copy /y "%PROJ%src\miniport%SUB%\obj%BUILD_ALT_DIR%\i386\%DRV%.sys" "%OUT%\" >nul
copy /y "%PROJ%src\display%SUB%\obj%BUILD_ALT_DIR%\i386\%DRV%.dll" "%OUT%\" >nul
copy /y "%PROJ%inf\nt4\prevga.inf" "%OUT%\" >nul

powershell -NoProfile -ExecutionPolicy Bypass -File "%PROJ%tools\pe-setver.ps1" -Major 4 -Minor 0 "%OUT%\%DRV%.sys" "%OUT%\%DRV%.dll"
if errorlevel 1 exit /b 1
echo Built: %OUT%

call :tools "%OUT%" uniconfig
if errorlevel 1 exit /b 1
if "%DRV%"=="unidual" exit /b 0

rem Windows 2000 to 7: the miniport without NT 4.0's full-screen part (NT 3.x takes
rem it too, see build_nt3.cmd), PnP INF, and a display DLL that also hooks the
rem drawing calls NT 4.0's GDI lacks (it would not load there).
set OUT5=%PROJ%out\prevga\nt5
if not exist "%OUT5%" mkdir "%OUT5%"
cd /d "%PROJ%src\miniport%SUB%"
build -cwgZ
if errorlevel 1 exit /b 1
copy /y "%PROJ%src\miniport%SUB%\obj%BUILD_ALT_DIR%\i386\%DRV%.sys" "%OUT5%\" >nul
if errorlevel 1 exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File "%PROJ%tools\pe-setver.ps1" -Major 4 -Minor 0 "%OUT5%\%DRV%.sys"
if errorlevel 1 exit /b 1
cd /d "%PROJ%src\display%SUB%"
set UNIEGA_NT5=1
build -cwgZ
if errorlevel 1 exit /b 1
set UNIEGA_NT5=
copy /y "%PROJ%src\display%SUB%\obj%BUILD_ALT_DIR%\i386\%DRV%.dll" "%OUT5%\" >nul
if errorlevel 1 exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File "%PROJ%tools\pe-setver.ps1" -Major 5 -Minor 0 "%OUT5%\%DRV%.dll"
if errorlevel 1 exit /b 1
copy /y "%PROJ%inf%SUB%\nt5\%DRV%*.inf" "%OUT5%\" >nul
call :tools "%OUT5%" uniconfig
if errorlevel 1 exit /b 1
echo Built: %OUT5%
exit /b 0

:tools
copy /y "%PROJ%tools\uniconfig\uniconfig.exe" "%~1\%2.exe" >nul && copy /y "%PROJ%tools\uniconfig\uniconfig.cpl" "%~1\%2.cpl" >nul
if errorlevel 1 (echo uniconfig is missing: run tools\uniconfig\build.cmd & exit /b 1)
exit /b 0
