@echo off
setlocal
set "TSC_BASH="
if exist "%ProgramFiles%\Git\bin\bash.exe" set "TSC_BASH=%ProgramFiles%\Git\bin\bash.exe"
if not defined TSC_BASH if exist "%LocalAppData%\Programs\Git\bin\bash.exe" set "TSC_BASH=%LocalAppData%\Programs\Git\bin\bash.exe"
if not defined TSC_BASH for /f "delims=" %%B in ('where bash.exe 2^>nul') do (
    if not defined TSC_BASH if /I not "%%B"=="%SystemRoot%\System32\bash.exe" set "TSC_BASH=%%B"
)
if not defined TSC_BASH (
    echo Git Bash or MSYS2 Bash is required. 1>&2
    exit /b 1
)
"%TSC_BASH%" "%~dp0build.sh" %*
exit /b %errorlevel%
