@echo off
rem Builds uniconfig.exe and its Control Panel item, uniconfig.cpl (no CRT), with the WDK 7.1 compiler.
rem uniconf3.exe is the same for Windows NT 3.x, see uniconfig.c. All are marked for version 3.10, because Windows NT 3.x refuses programs marked for a later one.
setlocal
if "%WDKROOT%"=="" set WDKROOT=D:\wdk71\root\WinDDK\7600.16385.win7_wdk.100208-1538
call %WDKROOT%\bin\setenv.bat %WDKROOT% fre x86 WXP no_oacr >nul
cd /d %~dp0
set INCLUDE=%WDKROOT%\inc\api;%WDKROOT%\inc\crt;%INCLUDE%
set L=%WDKROOT%\lib\wxp\i386
rc /founiconfig.res uniconfig.rc || exit /b 1
cl /nologo /O1 /GS- /W3 /c uniconfig.c /Founiconfig.obj || exit /b 1
link /nologo /entry:Start /subsystem:windows /nodefaultlib /release /out:uniconfig.exe uniconfig.obj uniconfig.res ^
  %L%\kernel32.lib %L%\user32.lib %L%\gdi32.lib %L%\advapi32.lib || exit /b 1
cl /nologo /O1 /GS- /W3 /DNT3X /c uniconfig.c /Founiconf3.obj || exit /b 1
link /nologo /entry:Start /subsystem:windows /nodefaultlib /release /out:uniconf3.exe uniconf3.obj uniconfig.res ^
  %L%\kernel32.lib %L%\user32.lib %L%\gdi32.lib %L%\advapi32.lib || exit /b 1
rc /focpl.res cpl.rc || exit /b 1
cl /nologo /O1 /GS- /W3 /c cpl.c /Focpl.obj || exit /b 1
link /nologo /dll /noentry /subsystem:windows /nodefaultlib /release /export:CPlApplet=_CPlApplet@16 ^
  /out:uniconfig.cpl cpl.obj cpl.res %L%\kernel32.lib %L%\user32.lib || exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0..\pe-setver.ps1" -Major 3 -Minor 10 "%~dp0uniconfig.exe" "%~dp0uniconf3.exe" "%~dp0uniconfig.cpl" || exit /b 1
echo built uniconfig.exe, uniconf3.exe and uniconfig.cpl
