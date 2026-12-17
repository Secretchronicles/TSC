@echo off
setlocal EnableExtensions DisableDelayedExpansion
if not exist "tsc\CMakeLists.txt" exit /b 1
if /i "%~1"=="install" goto package
if /i "%~1"=="package" goto package
if /i not "%~1"=="msys2" if /i not "%~1"=="vs2022" exit /b 1
call :findmsys
if defined MSYS2_ROOT goto ready
where choco >nul 2>nul
if errorlevel 1 (
    winget install --id MSYS2.MSYS2 --exact --location "%SystemDrive%\msys64" --accept-source-agreements --accept-package-agreements || exit /b 1
) else (
    choco install msys2 -y || exit /b 1
)
call :findmsys
:ready
set "bash=%MSYS2_ROOT%\usr\bin\bash.exe"
if not defined MSYS2_ROOT goto missing
if not exist "%bash%" goto missing
if not exist "%MSYS2_ROOT%\usr\bin\pacman.exe" goto missing
echo Using MSYS2 at "%MSYS2_ROOT%"
goto startmsys
:missing
echo Set MSYS2_ROOT to the MSYS2 installation directory. 1>&2
exit /b 1
:startmsys
set "MSYSTEM=UCRT64"
set "CHERE_INVOKING=1"
set "MSYS2_PATH_TYPE=minimal"
rem A core update can close the first shell. Finish in a fresh session.
"%bash%" -lc "pacman -Syu --noconfirm"
"%bash%" -lc "pacman -Syu --noconfirm" || exit /b 1
"%bash%" -lc "bash scripts/windows-packages.sh %~1" || exit /b 1
if /i "%~1"=="vs2022" goto visual
call :clean || exit /b 1
"%bash%" -lc "bash scripts/windows-msys2.sh"
exit /b %errorlevel%

:visual
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
set "use_choco="
where choco >nul 2>nul && set "use_choco=1"
call :findvs
if defined vs goto tools
if defined use_choco (
    choco install visualstudio2022buildtools -y || exit /b 1
    choco install visualstudio2022-workload-vctools -y --package-parameters "--includeRecommended" || exit /b 1
) else (
    call :winget Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" || exit /b 1
)
call :findvs
if not defined vs (
    echo VS 2022 C++ tools missing. Restart Windows if requested by the installer. 1>&2
    exit /b 1
)
:tools
if defined use_choco (
    choco install cmake.install git.install python312 -y || exit /b 1
) else (
    call :winget Kitware.CMake || exit /b 1
    call :winget Git.Git || exit /b 1
    call :winget Python.Python.3.12 || exit /b 1
)
call :clean || exit /b 1
call "%vs%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 || exit /b 1
set "PATH=%ProgramFiles%\CMake\bin;%ProgramFiles%\Git\cmd;%PATH%"
set "MSYS2_PATH_TYPE="
cd /d "%~dp0.." || exit /b 1
set "MSYSTEM="
set "PYTHON=%SystemDrive%\Python312\python.exe"
if not exist "%PYTHON%" set "PYTHON=%LocalAppData%\Programs\Python\Python312\python.exe"
if not exist "%PYTHON%" set "PYTHON=py"
if "%PYTHON%"=="py" (
    py -3.12 scripts\windows-vs.py
) else (
    "%PYTHON%" scripts\windows-vs.py
)
set "rc=%errorlevel%"
if not "%rc%"=="0" if exist "tsc\build\build.log" echo Build log: "%CD%\tsc\build\build.log" 1>&2
exit /b %rc%

:findvs
set "vs="
where vswhere.exe >nul 2>nul || exit /b 0
for /f "usebackq delims=" %%i in (`vswhere.exe -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%i"
exit /b 0

:winget
winget list --exact --id %1 --accept-source-agreements >nul 2>nul && exit /b 0
winget install --exact --accept-source-agreements --accept-package-agreements --id %*
exit /b %errorlevel%

:clean
rem Never follow a junction or symlink when replacing local output.
powershell.exe -NoProfile -Command ^
    "$ErrorActionPreference='Stop';" ^
    "foreach($p in 'tsc','tsc/build') {" ^
    "  if((Get-Item -Force -LiteralPath $p -ErrorAction SilentlyContinue).Attributes -band [IO.FileAttributes]::ReparsePoint) {throw ('Refusing linked directory '+$p)}" ^
    "};" ^
    "if(Test-Path -LiteralPath tsc/build) {Remove-Item -LiteralPath tsc/build -Recurse -Force};" ^
    "New-Item -ItemType Directory -Path tsc/build | Out-Null"
exit /b %errorlevel%

:findmsys
rem Respect an explicit root, even if it needs correcting.
if defined MSYS2_ROOT exit /b 0
if not defined ChocolateyToolsLocation set "ChocolateyToolsLocation=%SystemDrive%\tools"
for %%D in ("%SystemDrive%\msys64" "%ChocolateyToolsLocation%\msys64" "%SystemDrive%\tools\msys64") do (
    if exist "%%~D\usr\bin\bash.exe" if exist "%%~D\usr\bin\pacman.exe" (
        set "MSYS2_ROOT=%%~D"
        exit /b 0
    )
)
exit /b 0

:package
rem Package only a completed local build. Never run :clean or the compiler here.
if not exist "tsc\build\Release\tsc.exe" if not exist "tsc\build\tsc.exe" goto nobuild
if /i "%~1"=="install" goto runtime
if not exist "tsc\build\CPackConfig.cmake" goto nobuild
if not "%~2"=="7Z" if not "%~2"=="NSIS" exit /b 1
:runtime
call :findmsys
if not defined MSYS2_ROOT goto missing
set "PATH=%MSYS2_ROOT%\ucrt64\bin;%MSYS2_ROOT%\usr\bin;%PATH%"
if "%~2"=="NSIS" (
    if not exist "%MSYS2_ROOT%\ucrt64\bin\makensis.exe" (
        set "MSYSTEM=UCRT64"
        "%MSYS2_ROOT%\usr\bin\bash.exe" -lc "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-nsis" || exit /b 1
    )
)
findstr /b /c:"CMAKE_GENERATOR:INTERNAL=Visual Studio 17 2022" tsc\build\CMakeCache.txt >nul
if errorlevel 1 goto pack
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call :findvs
if not defined vs goto nobuild
call "%vs%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 || exit /b 1
set "PATH=%ProgramFiles%\CMake\bin;%PATH%"
:pack
pushd "%~dp0..\tsc\build" || exit /b 1
if /i "%~1"=="install" goto install
cpack -C Release -G %~2
set "rc=%errorlevel%"
if not "%rc%"=="0" goto packed
if "%~2"=="NSIS" goto packed
"%MSYS2_ROOT%\usr\bin\bash.exe" -c "bash ../../.github/scripts/check-windows-package.sh ./*.7z"
set "rc=%errorlevel%"
goto packed

:install
cmake --install . --config Release
set "rc=%errorlevel%"
:packed
popd
exit /b %rc%

:nobuild
echo Build TSC with option 1 or 2 first. 1>&2
exit /b 1
