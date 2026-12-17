@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if /i "%~1"=="msys2" goto msys2
if /i "%~1"=="vs2022" goto vs2022
if /i "%~1"=="play" goto play
if not "%~1"=="" goto legacy

:menu
echo.
echo TSC - Windows 11 x64
echo Builds replace tsc\build including previous packages.
echo 1. Clean build and package with MSYS2 UCRT64
echo 2. Clean build and package with Visual Studio 2022
echo 3. Run the last local build
echo Q. Quit
choice /c 123Q /n /m "Choose 1, 2, 3 or Q: "
if errorlevel 4 goto quit
if errorlevel 3 goto play
if errorlevel 2 goto vs2022
if errorlevel 1 goto msys2
goto quit

:play
if not exist "tsc\build\stage\bin\tsc.exe" (
    echo No staged game. Build with option 1 or 2 first.
    goto failed
)
pushd "tsc\build\stage" || goto failed
set "TSC_DATA_DIR="
bin\tsc.exe
set "result=%errorlevel%"
popd
goto done

:vs2022
set "target=vs2022"
goto build
:msys2
set "target=msys2"
:build
call scripts\build-windows.bat %target%
if errorlevel 1 goto failed
echo Game, NSIS installer and 7-Zip archive ready in tsc\build.
set "result=0"
goto done

:failed
echo TSC command failed. See the error above. 1>&2
set "result=1"
:done
if "%~1"=="" goto menu
popd
exit /b %result%

:quit
popd
exit /b 0

:legacy
set "TSC_BASH="
if exist "%ProgramFiles%\Git\bin\bash.exe" set "TSC_BASH=%ProgramFiles%\Git\bin\bash.exe"
if not defined TSC_BASH if exist "%LocalAppData%\Programs\Git\bin\bash.exe" set "TSC_BASH=%LocalAppData%\Programs\Git\bin\bash.exe"
if not defined TSC_BASH for /f "delims=" %%B in ('where bash.exe 2^>nul') do (
    if not defined TSC_BASH if /I not "%%B"=="%SystemRoot%\System32\bash.exe" set "TSC_BASH=%%B"
)
if not defined TSC_BASH (
    echo Git Bash or MSYS2 Bash is required. 1>&2
    popd
    exit /b 1
)
"%TSC_BASH%" "%~dp0build.sh" %*
set "result=%errorlevel%"
popd
exit /b %result%
