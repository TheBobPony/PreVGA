@echo off
rem Builds setup.exe (no CRT) with the WDK 7.1 compiler. One program serves every
rem card, Windows 95 to ME and NT 3.1 to 7. It is marked for version 3.10, because
rem Windows NT 3.x refuses programs marked for a later one.
setlocal
if "%WDKROOT%"=="" set WDKROOT=D:\wdk71\root\WinDDK\7600.16385.win7_wdk.100208-1538
call %WDKROOT%\bin\setenv.bat %WDKROOT% fre x86 WXP no_oacr >nul
cd /d %~dp0
set INCLUDE=%WDKROOT%\inc\api;%WDKROOT%\inc\crt;%INCLUDE%
set L=%WDKROOT%\lib\wxp\i386
rc /i %WDKROOT%\inc\api /fosetup.res setup.rc || exit /b 1
cl /nologo /O1 /GS- /W3 /c setup.c /Fosetup.obj || exit /b 1
link /nologo /entry:Start /subsystem:windows /nodefaultlib /release /out:setup.exe setup.obj setup.res ^
  %L%\kernel32.lib %L%\user32.lib %L%\gdi32.lib %L%\advapi32.lib %L%\setupapi.lib ^
  %L%\delayimp.lib /delayload:setupapi.dll || exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0..\pe-setver.ps1" -Major 3 -Minor 10 "%~dp0setup.exe" || exit /b 1
echo built setup.exe
