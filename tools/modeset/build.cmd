@echo off
rem Builds modeset.exe, a display mode switcher for testing (no CRT), with the WDK 7.1 compiler.
setlocal
set WDKROOT=D:\wdk71\root\WinDDK\7600.16385.win7_wdk.100208-1538
call %WDKROOT%\bin\setenv.bat %WDKROOT% fre x86 WXP no_oacr >nul
cd /d %~dp0
set INCLUDE=%WDKROOT%\inc\api;%WDKROOT%\inc\crt;%INCLUDE%
set L=%WDKROOT%\lib\wxp\i386
cl /nologo /O1 /GS- /W3 /c modeset.c /Fomodeset.obj || exit /b 1
link /nologo /entry:Start /subsystem:windows /nodefaultlib /out:modeset.exe modeset.obj ^
  %L%\kernel32.lib %L%\user32.lib %L%\gdi32.lib || exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File ..\pe-setver.ps1 -Major 3 -Minor 10 modeset.exe
echo built modeset.exe
