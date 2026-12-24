@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
if /i "%~1"=="msys2" goto msys2
if /i "%~1"=="vs2022" goto vs2022
if /i "%~1"=="play" goto play
if /i "%~1"=="view-config" goto view_config
if /i "%~1"=="delete-config" goto delete_config
if /i "%~1"=="install" goto install
if /i "%~1"=="package-nsis" goto nsis
if /i "%~1"=="package-7z" goto archive
if "%~1"=="" goto menu
if /i "%~1"=="--list" (
    echo == Local Windows builds ==
    echo   msys2   Build TSC with MSYS2 UCRT64
    echo   vs2022  Build TSC with Visual Studio 2022
    echo   play    Run TSC
    echo   install Install TSC to tsc\build\stage
    echo   package-nsis   Package TSC to an NSIS installer
    echo   package-7z     Package TSC to a portable archive
)
call :findbash
if not defined TSC_BASH goto failed
"%TSC_BASH%" "%~dp0build.sh" %*
set "result=%errorlevel%"
goto done

:menu
echo.
echo == TSC - Windows 11 x64 ==
echo.
echo Local builds - replace tsc\build including previous packages
echo   1. Build TSC with MSYS2 UCRT64
echo   2. Build TSC with Visual Studio 2022
echo.
echo Game and tests
echo   3. Run TSC
echo   4. Run standalone tests
if defined APPDATA echo   V. View TSC config file at "%APPDATA%\tsc\config.xml"
if defined APPDATA echo   D. Delete TSC config file at "%APPDATA%\tsc\config.xml"
echo.
echo GitHub Actions
echo   5. Hosted packages
echo   6. Workflow management
echo   7. Releases
echo.
echo Install and package the last build
echo   I. Install TSC to tsc\build\stage
echo   8. Package TSC to an NSIS installer
echo   9. Package TSC to a portable 7-Zip archive
echo.
echo   Q. Quit
choice /c 123456789IVDQ /n /m "Select: "
if errorlevel 13 goto quit
if errorlevel 12 goto delete_config
if errorlevel 11 goto view_config
if errorlevel 10 goto install
if errorlevel 9 goto archive
if errorlevel 8 goto nsis
if errorlevel 7 goto releases
if errorlevel 6 goto workflows
if errorlevel 5 goto packages
if errorlevel 4 goto tests
if errorlevel 3 goto play
if errorlevel 2 goto vs2022
if errorlevel 1 goto msys2
goto quit

:view_config
set "config_action=view"
goto config
:delete_config
set "config_action=delete"
:config
if not defined APPDATA (
    echo Error: APPDATA is not set. Cannot locate the TSC config file. 1>&2
    goto config_error
)
set "config_file=%APPDATA%\tsc\config.xml"
if not exist "%config_file%" (
    echo Error: TSC config file "%config_file%" does not exist. 1>&2
    goto config_error
)
rem Check the actual attributes. A trailing backslash and dot can resolve to the file itself.
for %%F in ("%config_file%") do set "config_attrs=%%~aF"
if not defined config_attrs goto config_invalid
if /i "%config_attrs:~0,1%"=="d" goto config_invalid
if "%config_action%"=="view" (
    more "%config_file%"
    if errorlevel 1 (
        echo Error: Could not view "%config_file%". 1>&2
        goto config_error
    )
    goto menu_or_done
)
echo Close TSC first. This resets all settings in "%config_file%".
choice /c YN /n /m "Delete this file? [Y/N] "
if errorlevel 2 goto menu_or_done
if not errorlevel 1 goto menu_or_done
del "%config_file%"
if exist "%config_file%" (
    echo Error: Could not delete "%config_file%". 1>&2
    goto config_error
)
echo Deleted "%config_file%".
goto menu_or_done

:config_invalid
echo Error: "%config_file%" is not a regular file. 1>&2
:config_error
set "result=1"
goto done

:menu_or_done
set "result=0"
goto done

:install
call scripts\build-windows.bat install
if errorlevel 1 goto failed
echo Installed TSC to tsc\build\stage.
set "result=0"
goto done

:play
if exist "tsc\build\Release\tsc.exe" goto playvs
if not exist "tsc\build\tsc.exe" (
    echo No game found. Build with option 1 or 2 first.
    goto failed
)
setlocal
call :findbash
set "game_dir=tsc\build"
goto launch

:playvs
setlocal
rem windows-vs.py configures CMAKE_PREFIX_PATH with XML first, then vcpkg.
rem glibmm imports additional GLib DLLs that vcpkg did not copy beside tsc.exe.
set "vcpkg_bin="
for /f "tokens=2,* delims==;" %%A in ('findstr /b /c:"CMAKE_PREFIX_PATH:" tsc\build\CMakeCache.txt') do set "vcpkg_bin=%%B/bin"
if not defined vcpkg_bin (
    echo Missing Visual Studio dependency paths. Rebuild with option 2. 1>&2
    endlocal
    goto failed
)
set "PATH=%CD%\tsc\build\xml\bin;%vcpkg_bin:/=\%;%PATH%"
set "game_dir=tsc\build\Release"
:launch
set "TSC_DATA_DIR=%~dp0tsc\data"
set "TSC_TRANSLATION_DIR=%~dp0tsc\build\translations"
pushd "%game_dir%" || (endlocal & goto failed)
.\tsc.exe
set "result=%errorlevel%"
popd
endlocal & set "result=%result%"
goto done

:vs2022
set "target=vs2022"
set "build_label=Visual Studio 2022"
goto build
:msys2
set "target=msys2"
set "build_label=MSYS2 Windows"
:build
call :clock_centiseconds started
call scripts\build-windows.bat %target%
set "build_status=%errorlevel%"
call :clock_centiseconds finished
rem Allow for a build crossing midnight.
set /a "elapsed=(finished-started+8640000) %% 8640000 / 100"
set /a "minutes=elapsed / 60, seconds=elapsed %% 60"
echo Building TSC %build_label% version took %minutes%min %seconds%sec
if not "%build_status%"=="0" goto failed
echo TSC ready. Choose 3 to run, I to install, or 8 or 9 to package.
set "result=0"
goto done

:clock_centiseconds
rem Pad single-digit hours and prefix each field to avoid octal 08 and 09.
set "stamp=%time: =0%"
set /a "%~1=(1%stamp:~0,2%-100)*360000+(1%stamp:~3,2%-100)*6000+(1%stamp:~6,2%-100)*100+1%stamp:~9,2%-100"
exit /b 0

:nsis
set "format=NSIS"
goto package
:archive
set "format=7Z"
:package
call scripts\build-windows.bat package %format%
if errorlevel 1 goto failed
echo Package ready in tsc\build.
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

:tests
call :bash test
goto done
:packages
call :bash --menu "Hosted packages"
goto done
:workflows
call :bash --menu "Workflow management"
goto done
:releases
call :bash --menu "Releases"
goto done

:bash
setlocal
call :findbash
if not defined TSC_BASH exit /b 1
"%TSC_BASH%" "%~dp0build.sh" %*
exit /b %errorlevel%

:findbash
set "TSC_BASH="
if not defined MSYS2_ROOT if defined ChocolateyToolsLocation set "MSYS2_ROOT=%ChocolateyToolsLocation%\msys64"
for %%D in ("%MSYS2_ROOT%" "%SystemDrive%\msys64" "%SystemDrive%\tools\msys64") do (
    if not defined TSC_BASH if exist "%%~D\usr\bin\pacman.exe" if exist "%%~D\usr\bin\bash.exe" (
        set "TSC_BASH=%%~D\usr\bin\bash.exe"
        set "PATH=%%~D\ucrt64\bin;%%~D\usr\bin;%PATH%"
        set "MSYSTEM=UCRT64"
    )
)
if not defined TSC_BASH if exist "%ProgramFiles%\Git\bin\bash.exe" set "TSC_BASH=%ProgramFiles%\Git\bin\bash.exe"
if not defined TSC_BASH if exist "%LocalAppData%\Programs\Git\bin\bash.exe" set "TSC_BASH=%LocalAppData%\Programs\Git\bin\bash.exe"
if not defined TSC_BASH for /f "delims=" %%B in ('where bash.exe 2^>nul') do (
    if not defined TSC_BASH if /I not "%%B"=="%SystemRoot%\System32\bash.exe" set "TSC_BASH=%%B"
)
if not defined TSC_BASH (
    echo Git Bash or MSYS2 Bash is required. 1>&2
    exit /b 1
)
exit /b 0
