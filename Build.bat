@echo off
rem Builds Launcher, PackageCreator and Tests into the Bin folder.
rem Uses Visual Studio when installed, otherwise MinGW (g++ in PATH).
setlocal
cd /d "%~dp0"

if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" goto configure
where g++ >nul 2>nul || goto configure
set GENERATOR=-G "MinGW Makefiles"
where mingw32-make >nul 2>nul && goto configure
set GENERATOR=-G "MinGW Makefiles" -DCMAKE_MAKE_PROGRAM=make

:configure
cmake -S . -B Build %GENERATOR% -DCMAKE_BUILD_TYPE=Release || goto failed
cmake --build Build --config Release --parallel || goto failed
Bin\Tests.exe || goto failed

choice /c NY /n /m "Digitally sign Launcher.exe? [N/Y] "
if errorlevel 3 goto complete
if not errorlevel 2 goto complete

set "PSModulePath=%SystemRoot%\System32\WindowsPowerShell\v1.0\Modules"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Resources\SignLauncher.ps1" -Exe "%~dp0Bin\Launcher.exe" || goto signingFailed

:complete
echo.
echo Build complete. Output: %~dp0Bin
exit /b 0

:signingFailed
echo.
echo Launcher.exe signing failed.
exit /b 1

:failed
echo.
echo Build failed.
exit /b 1
