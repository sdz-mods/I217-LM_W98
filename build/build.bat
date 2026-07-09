@echo off
rem ===========================================================================
rem  build.bat - compile e1000w98.sys with Visual C++ 6.0 + the Windows 2000 DDK.
rem  See ../BUILD.md for the full from-scratch setup. Edit the two paths below to
rem  match your install, then just run this from a normal command prompt.
rem ===========================================================================
setlocal

rem --- EDIT: root of your installed Windows 2000 DDK (contains inc\ and lib\) ---
if "%DDK%"=="" set DDK=C:\NTDDK
rem --- EDIT: Visual C++ 6.0 install (VC98 folder) if it is not the default -----
if "%VC98%"=="" set VC98=C:\Program Files\Microsoft Visual Studio\VC98

call "%VC98%\Bin\VCVARS32.BAT" >nul 2>&1
if not exist "%VC98%\Bin\cl.exe" (echo ERROR: VC6 cl.exe not found under "%VC98%" & exit /b 1)

cd /d "%~dp0..\src"
set INCLUDE=%CD%;%DDK%\inc\ddk;%DDK%\inc;%INCLUDE%
rem  Win2000 DDK installs libs under lib\i386\free; the CAB-reconstructed tree uses
rem  libfre\i386 - include both so either layout works.
set LIB=%DDK%\lib\i386\free;%DDK%\libfre\i386;%LIB%

set CF=/c /nologo /Zp8 /Gy /W3 /Gz /D_X86_=1 /Di386=1 /DWIN32=100 /DWINNT=1 /D_WIN32_WINNT=0x0500 /DNDIS50_MINIPORT /DNDIS_MINIPORT_DRIVER /DBINARY_COMPATIBLE=1 /FIcompat_vc6.h

for %%f in (ndis hardware send interrupt info debug intrlck dbgser w9xio) do (
    cl %CF% %%f.c
    if errorlevel 1 goto err
)

link /nologo /release /driver /align:512 /base:0x10000 /subsystem:native ^
     /entry:DriverEntry@8 /nodefaultlib /out:"%~dp0..\e1000w98.sys" ^
     ndis.obj hardware.obj send.obj interrupt.obj info.obj debug.obj ^
     intrlck.obj dbgser.obj w9xio.obj ndis.lib
if errorlevel 1 goto err

del *.obj >nul 2>&1
echo.
echo ======================================================
echo  Built: %~dp0..\e1000w98.sys
echo ======================================================
goto :eof

:err
echo.
echo BUILD FAILED - check the errors above (see ..\BUILD.md).
exit /b 1
