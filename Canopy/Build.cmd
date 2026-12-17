@echo off
setlocal
cd /d "%~dp0"
for /f "tokens=*" %%v in ('"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "VSROOT=%%v"
if not defined VSROOT exit /b 2
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 3
if not exist bin mkdir bin
if not exist "%TEMP%\CanopyBuild" mkdir "%TEMP%\CanopyBuild"
set "B=%TEMP%\CanopyBuild"
set "CC=cl /nologo /O2 /EHsc /W4 /std:c++20 /permissive- /utf-8 /MT /DUNICODE /D_UNICODE /DNDEBUG"
%CC% /LD src\extension.cpp /Fo"%B%\extension.obj" /Fe"bin\CanopyEye_x64.dll" /link /IMPLIB:"%B%\eye.lib" ws2_32.lib || exit /b 1
%CC% src\bridge.cpp /Fo"%B%\bridge.obj" /Fe"bin\Canopy.exe" /link d3d11.lib d3dcompiler.lib dxgi.lib dwmapi.lib windowsapp.lib user32.lib gdi32.lib ws2_32.lib windowscodecs.lib ole32.lib || exit /b 1
%CC% src\test.cpp /Fo"%B%\test.obj" /Fe"bin\Check.exe" /link /IMPLIB:"%B%\check.lib" ws2_32.lib || exit /b 1
%CC% src\reticle_test.cpp /Fo"%B%\reticle_test.obj" /Fe"bin\CheckReticle.exe" || exit /b 1
%CC% src\render_test.cpp /Fo"%B%\render_test.obj" /Fe"bin\CheckGraphics.exe" /link d3d11.lib d3dcompiler.lib dxgi.lib dwmapi.lib windowsapp.lib user32.lib windowscodecs.lib ole32.lib || exit /b 1
"%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize+ /target:winexe /platform:x64 /codepage:65001 /out:"..\Fly Canopy.exe" /reference:System.Drawing.dll /reference:System.Windows.Forms.dll /reference:System.IO.Compression.dll src\Session.cs src\Launcher.cs || exit /b 1
exit /b 0
