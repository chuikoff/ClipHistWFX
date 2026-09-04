@echo off
setlocal
cd /d "%~dp0"

set VSWHERE="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`%VSWHERE% -latest -property installationPath`) do set VSROOT=%%i

set OUTDIR=%~dp0bin
if not exist "%OUTDIR%\x64" mkdir "%OUTDIR%\x64"
if not exist "%OUTDIR%\x86" mkdir "%OUTDIR%\x86"

call :build "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" ClipHist.wfx64 x64 cliphist-dump.exe
if errorlevel 1 exit /b 1
call :build "%VSROOT%\VC\Auxiliary\Build\vcvars32.bat" ClipHist.wfx x86 cliphist-dump32.exe
if errorlevel 1 exit /b 1

copy /Y "%~dp0pluginst.inf" "%OUTDIR%\pluginst.inf" >nul
copy /Y "%~dp0README.md" "%OUTDIR%\README.md" >nul
copy /Y "%~dp0LICENSE" "%OUTDIR%\LICENSE" >nul

set /p VER=<"%~dp0VERSION"
set ZIP=%OUTDIR%\ClipHist-%VER%.zip
if exist "%ZIP%" del /q "%ZIP%"
powershell -NoProfile -Command "Compress-Archive -LiteralPath '%OUTDIR%\ClipHist.wfx','%OUTDIR%\ClipHist.wfx64','%OUTDIR%\pluginst.inf','%OUTDIR%\README.md','%OUTDIR%\LICENSE' -DestinationPath '%ZIP%' -Force"
if errorlevel 1 exit /b 1

echo.
echo Built %OUTDIR%\ClipHist.wfx
echo Built %OUTDIR%\ClipHist.wfx64
echo Built %OUTDIR%\cliphist-dump.exe
echo Built %OUTDIR%\cliphist-dump32.exe
echo Packed %ZIP%
exit /b 0

:build
setlocal
set VCVARS=%~1
set OUTNAME=%~2
set OBJDIR=%~3
set DUMPNAME=%~4

call "%VCVARS%" >nul
if errorlevel 1 (
  echo Failed to load %VCVARS%
  endlocal
  exit /b 1
)

set INCLUDES=/I"%WindowsSdkDir%Include\%WindowsSDKVersion%cppwinrt" /I"%~dp0src"
set COMMON=/nologo /EHsc /O2 /MT /utf-8 /std:c++20 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DWINRT_LEAN_AND_MEAN %INCLUDES%

rc /nologo /fo "%OUTDIR%\%OBJDIR%\cliphist.res" res\cliphist.rc
if errorlevel 1 (
  endlocal
  exit /b 1
)

cl %COMMON% /LD ^
  src\plugin.cpp src\clipboard.cpp ^
  /Fe"%OUTDIR%\%OUTNAME%" ^
  /Fo"%OUTDIR%\%OBJDIR%\\" ^
  /link /DEF:ClipHist.def "%OUTDIR%\%OBJDIR%\cliphist.res" windowsapp.lib ole32.lib user32.lib shell32.lib runtimeobject.lib
if errorlevel 1 (
  endlocal
  exit /b 1
)

cl %COMMON% ^
  test\dump.cpp src\clipboard.cpp ^
  /Fe"%OUTDIR%\%DUMPNAME%" ^
  /Fo"%OUTDIR%\%OBJDIR%\\" ^
  /link windowsapp.lib ole32.lib user32.lib shell32.lib runtimeobject.lib
if errorlevel 1 (
  endlocal
  exit /b 1
)

endlocal
exit /b 0
