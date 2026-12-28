@echo off
setlocal
cd /d "%~dp0"
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not defined VCVARS if exist "%VSW%" for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARS=%%i\VC\Auxiliary\Build\vcvarsall.bat"
if not exist "%VCVARS%" echo Visual Studio with C++ was not found. Set VCVARS to vcvarsall.bat. & exit /b 1
call "%VCVARS%" x86 >nul || exit /b 1
cl /nologo /std:c++17 /EHsc /W3 /MT /utf-8 /O2 /LD codriver.cpp /Fe:..\Co-driver.dll || exit /b 1
del codriver.obj ..\Co-driver.exp ..\Co-driver.lib 2>nul
echo Done: Co-driver.dll
