@echo off
rem Build UniEGA for Windows NT 3.1/3.5/3.51 and stage out\prevga\nt3.
rem
rem The miniport is the common one (built by build_nt4.cmd). The display DLL is
rem rebuilt here with UNIEGA_NT3: on NT 3.x it is a user-mode DLL in CSRSS that
rem imports GDI from WINSRV.dll and memory/IOCTL calls from KERNEL32.dll, with
rem no entry point, like NT 3.x's own framebuf.dll and vga.dll.
setlocal
if "%WDKROOT%"=="" set WDKROOT=D:\wdk71\root\WinDDK\7600.16385.win7_wdk.100208-1538
set PROJ=%~dp0
rem Arguments, in any order: "cga" builds UniCGA, "herc" UniHerc, "mda" UniMDA,
rem "pcp" UniPCP (ColorPlus), "tga" UniTGA (Tandy), "sega" UniSEGA (SuperEGA);
rem "debug" logs to VBox.log.
set DRV=uniega
set SUB=
set UNIEGA_DEBUG=
set DEF=
set SCREEN=screen
for %%A in (%*) do (
    if /i "%%A"=="debug" set UNIEGA_DEBUG=1
    if /i "%%A"=="cga" (set DRV=unicga& set SUB=\cga& set DEF=UNICGA& set SCREEN=screencga)
    if /i "%%A"=="herc" (set DRV=uniherc& set SUB=\herc& set DEF=UNIHERC& set SCREEN=screencga)
    if /i "%%A"=="mda" (set DRV=unimda& set SUB=\mda& set DEF=UNIMDA& set SCREEN=screenmda)
    if /i "%%A"=="pcp" (set DRV=unipcp& set SUB=\pcp& set DEF=UNIPCP& set SCREEN=screen4c)
    if /i "%%A"=="tga" (set DRV=unitga& set SUB=\tga& set DEF=UNITGA& set SCREEN=screen4c)
    if /i "%%A"=="sega" (set DRV=unisega& set SUB=\sega& set DEF=UNISEGA& set SCREEN=screen)
)
set DBG=
if defined UNIEGA_DEBUG set DBG=/DUNIEGA_VBOXLOG
set RCDEF=
if defined DEF set RCDEF=/d%DEF%
if defined DEF set DBG=%DBG% /D%DEF%
rem UNIEGA_TEST480=1 builds a 640x480 (mode 12h) test variant.
if defined UNIEGA_TEST480 set DBG=%DBG% /DUNIEGA_TEST480

call "%PROJ%build_nt4.cmd" %*
if errorlevel 1 exit /b 1

call %WDKROOT%\bin\setenv.bat %WDKROOT% fre x86 WXP no_oacr >nul
if errorlevel 1 exit /b 1

set SRC=%PROJ%src\display
set OBJ=%PROJ%src\display3x\obj%SUB%
set OUT=%PROJ%out\prevga\nt3
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%OUT%" mkdir "%OUT%"
set LIB_X86=%WDKROOT%\lib\wxp\i386

cd /d "%OBJ%"
link /lib /nologo /machine:x86 /def:"%PROJ%src\display3x\winsrv.def" /out:winsrv.lib >nul
if errorlevel 1 exit /b 1

cl /nologo /c /Gz /O2 /Oy- /GS- /W3 /Zl /Gy ^
   /DUNIEGA_NT3 %DBG% /D_X86_=1 /Di386=1 /DSTD_CALL /DWIN32=100 ^
   /D_WIN32_WINNT=0x0501 /DWINVER=0x0501 /DNDEBUG ^
   /I"%WDKROOT%\inc\api" /I"%WDKROOT%\inc\crt" /I"%WDKROOT%\inc\ddk" /I"%SRC%" /I"%PROJ%src\display3x\res" ^
   "%SRC%\enable.c" "%SRC%\%SCREEN%.c" "%SRC%\pointer.c" "%SRC%\draw.c" "%SRC%\misc.c" "%SRC%\debug.c" "%PROJ%src\display3x\res3.c"
if errorlevel 1 exit /b 1

rc %RCDEF% /dUNIEGA_NT3 /i "%WDKROOT%\inc\api" /fo uniega.res "%SRC%\uniega.rc"
if errorlevel 1 exit /b 1

link /nologo /dll /noentry /nodefaultlib /release /opt:ref /machine:x86 ^
   /subsystem:native /base:0x62300000 /out:%DRV%.dll ^
   /export:DrvEnableDriver=_DrvEnableDriver@12 /export:DrvDisableDriver=_DrvDisableDriver@0 ^
   enable.obj %SCREEN%.obj pointer.obj draw.obj misc.obj debug.obj res3.obj uniega.res ^
   winsrv.lib "%LIB_X86%\kernel32.lib" @"%PROJ%src\display3x\winsrv.rsp"
if errorlevel 1 exit /b 1

rem NT 3.1 only loads drivers whose section and file alignment is at least 512
rem bytes ("not a valid Windows NT application" otherwise; the WDK uses 0x80),
rem so relink the common miniport object for the NT 3.x disk.
link /nologo /driver /align:0x200 /stub:"%LIB_X86%\..\stub512.com" /machine:x86 ^
   /subsystem:native /entry:DriverEntry@8 /base:0x10000 /release /nodefaultlib ^
   /opt:ref /opt:icf /incremental:no /merge:.rdata=.text /section:INIT,d /out:%DRV%.sys ^
   "%PROJ%src\miniport%SUB%\objfre_wxp_x86\i386\uniega.obj" "%LIB_X86%\videoprt.lib"
if errorlevel 1 exit /b 1

copy /y %DRV%.dll "%OUT%\" >nul
copy /y %DRV%.sys "%OUT%\" >nul
copy /y "%PROJ%inf\nt3\oemsetup.inf" "%OUT%\" >nul
copy /y "%PROJ%inf\nt3\*.fon" "%OUT%\" >nul
rem Short names: NT 3.1 has no long ones on FAT disks.
copy /y "%PROJ%tools\uniconfig\uniconfig.exe" "%OUT%\uniconfg.exe" >nul && copy /y "%PROJ%tools\uniconfig\uniconfig.cpl" "%OUT%\uniconfg.cpl" >nul
if errorlevel 1 exit /b 1
rem Setup's TAGFILE for "PreVGA Driver Disk".
echo PreVGA> "%OUT%\disk1"

rem NT 3.1 refuses images that ask for a newer OS/subsystem version.
powershell -NoProfile -ExecutionPolicy Bypass -File "%PROJ%tools\pe-setver.ps1" -Major 3 -Minor 10 "%OUT%\%DRV%.sys" "%OUT%\%DRV%.dll"
if errorlevel 1 exit /b 1
echo Built: %OUT%
