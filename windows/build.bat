@echo off
REM Build Quiet for Windows with the Visual Studio C++ compiler.
REM
REM 1. Install Visual Studio Build Tools (C++ workload) and the Windows 10/11 SDK.
REM 2. Get the WebView2 SDK: the NuGet package Microsoft.Web.WebView2.
REM    Unzip it, then set WV2 below to its folder, e.g.
REM    set WV2=C:\pkgs\Microsoft.Web.WebView2.1.0.0\build\native
REM 3. Run this from a "Developer Command Prompt for VS".
REM
REM Needs quiet.ico in this folder (see assets\quiet-logo.ico).

if "%WV2%"=="" set WV2=C:\pkgs\Microsoft.Web.WebView2\build\native
set ARCH=x64

rc /nologo quiet.rc
cl /nologo /EHsc /std:c++17 /O2 /W3 /D_CRT_SECURE_NO_WARNINGS quiet_win.cpp quiet.res ^
  /I"%WV2%\include" ^
  /link /OUT:quiet.exe /SUBSYSTEM:WINDOWS ^
  "%WV2%\%ARCH%\WebView2Loader.dll.lib" dwmapi.lib gdi32.lib ^
  /MANIFEST:EMBED /MANIFESTINPUT:quiet.manifest
echo Done. Output: quiet.exe
