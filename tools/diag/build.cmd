@echo off
rem Builds diag.exe (no CRT) with the WDK 7.1 compiler, for NT 3.x/4.0 guests.
setlocal
set WDKROOT=D:\wdk71\root\WinDDK\7600.16385.win7_wdk.100208-1538
call %WDKROOT%\bin\setenv.bat %WDKROOT% fre x86 WXP no_oacr >nul
cd /d %~dp0
set INCLUDE=%WDKROOT%\inc\api;%WDKROOT%\inc\crt;%INCLUDE%
cl /nologo /O1 /GS- /W3 /c diag.c /Fodiag.obj || exit /b 1
link /nologo /entry:Start /subsystem:windows,4.00 /osversion:4.0 /nodefaultlib ^
  /out:diag.exe diag.obj %WDKROOT%\lib\wxp\i386\kernel32.lib ^
  %WDKROOT%\lib\wxp\i386\user32.lib %WDKROOT%\lib\wxp\i386\gdi32.lib %WDKROOT%\lib\wxp\i386\advapi32.lib || exit /b 1
echo built diag.exe
