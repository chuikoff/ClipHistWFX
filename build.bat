@echo off
setlocal
cd /d "%~dp0"

set VSWHERE="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`%VSWHERE% -latest -property installationPath`) do set VSROOT=%%i
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
  echo Failed to load vcvars64.bat
  exit /b 1
)

set OUTDIR=%~dp0bin
if not exist "%OUTDIR%" mkdir "%OUTDIR%"

set INCLUDES=/I"%WindowsSdkDir%Include\%WindowsSDKVersion%cppwinrt" /I"%~dp0src"

set COMMON=/nologo /EHsc /O2 /utf-8 /std:c++20 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DWINRT_LEAN_AND_MEAN %INCLUDES%

rc /nologo /fo "%OUTDIR%\cliphist.res" res\cliphist.rc
if errorlevel 1 exit /b 1

cl %COMMON% /LD ^
  src\plugin.cpp src\clipboard.cpp ^
  /Fe"%OUTDIR%\ClipHist.wfx64" ^
  /Fo"%OUTDIR%\\" ^
  /link /DEF:ClipHist.def "%OUTDIR%\cliphist.res" windowsapp.lib ole32.lib user32.lib shell32.lib runtimeobject.lib
if errorlevel 1 exit /b 1

cl %COMMON% ^
  test\dump.cpp src\clipboard.cpp ^
  /Fe"%OUTDIR%\cliphist-dump.exe" ^
  /Fo"%OUTDIR%\\" ^
  /link windowsapp.lib ole32.lib user32.lib shell32.lib runtimeobject.lib
if errorlevel 1 exit /b 1

copy /Y "%~dp0pluginst.inf" "%OUTDIR%\pluginst.inf" >nul
copy /Y "%~dp0README.md" "%OUTDIR%\README.md" >nul

echo.
echo Built %OUTDIR%\ClipHist.wfx64
echo Built %OUTDIR%\cliphist-dump.exe
