"""Check both local build paths without installing packages or touching tsc/build."""
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from unittest.mock import patch

root = Path(__file__).resolve().parents[1]
launcher = (root / "scripts/build-windows.bat").read_text()
before, after = launcher.split("choco install msys2 -y")
assert "call :findmsys\nif defined MSYS2_ROOT goto ready" in before
assert "call :findmsys\n:ready" in after
lookup = launcher.split("\n:findmsys\n")[1]
assert lookup.index("if defined MSYS2_ROOT exit /b 0") < lookup.index("for %%D")
for directory in (r"%SystemDrive%\msys64", r"%SystemDrive%\tools\msys64",
                  r"%ChocolateyToolsLocation%\msys64"):
    assert f'"{directory}"' in lookup
for program in ("bash", "pacman"):
    assert rf'if exist "%%~D\usr\bin\{program}.exe"' in lookup

menu = (root / "build.bat").read_text()
assert r'D. Delete TSC config file at "%APPDATA%\tsc\config.xml"' in menu
assert menu.index(r'V. View TSC config file at "%APPDATA%\tsc\config.xml"') < menu.index("D. Delete TSC")
assert "choice /c 123456789IVDQ" in menu and "if errorlevel 12 goto delete_config" in menu
assert "if errorlevel 11 goto view_config" in menu
config = menu.split("\n:config\n")[1].split("\n:install\n")[0]
assert r'set "config_file=%APPDATA%\tsc\config.xml"' in config
assert r'%config_file%\.' not in config
assert config.index('if not exist "%config_file%"') < config.index('more "%config_file%"')
assert 'does not exist. 1>&2' in config
assert '%%~aF' in config and 'if /i "%config_attrs:~0,1%"=="d" goto config_invalid' in config
assert config.index("choice /c YN") < config.index('del "%config_file%"')
assert "if errorlevel 2 goto menu_or_done" in config

assert 'set "build_label=MSYS2 Windows"' in menu
assert 'set "build_label=Visual Studio 2022"' in menu
assert 'echo Building TSC %build_label% version took %minutes%min %seconds%sec' in menu
if os.name == "nt":
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        (folder / "scripts").mkdir()
        (folder / "build.bat").write_text(menu)
        for target, status in (("vs2022", 0), ("msys2", 1)):
            (folder / "scripts/build-windows.bat").write_text(f"@exit /b {status}\n")
            result = subprocess.run(["cmd", "/d", "/c", "build.bat", target],
                                    cwd=folder, capture_output=True, text=True)
            assert result.returncode == status
            label = "Visual Studio 2022" if target == "vs2022" else "MSYS2 Windows"
            assert f"Building TSC {label} version took 0min " in result.stdout

# On Windows also exercise the actual cmd.exe path checks and pager.
if os.name == "nt":
    with tempfile.TemporaryDirectory() as tmp:
        appdata = Path(tmp) / "Player & Settings"
        xml = appdata / "tsc" / "config.xml"
        xml.parent.mkdir(parents=True)

        def config_command(action, answer="", expected=0):
            result = subprocess.run(
                ["cmd.exe", "/d", "/c", "build.bat", action], cwd=root,
                env=dict(os.environ, APPDATA=str(appdata)), input=answer,
                text=True, capture_output=True, timeout=15, errors="replace")
            assert result.returncode == expected, result
            return result.stdout + result.stderr

        for action in ("view-config", "delete-config"):
            assert "does not exist" in config_command(action, expected=1)
        xml.write_text("<settings/>\n")
        assert "<settings/>" in config_command("view-config")
        config_command("delete-config", "N\n")
        assert xml.is_file()
        config_command("delete-config", "Y\n")
        assert not xml.exists()
        xml.mkdir()
        (xml / "keep").touch()
        assert "not a regular file" in config_command("delete-config", "Y\n", expected=1)
        assert (xml / "keep").exists()

for section in ("Hosted packages", "Workflow management", "Releases"):
    assert f'call :bash --menu "{section}"' in menu
assert "call :bash test" in menu
assert r'build\tsc.exe' in menu.split(':play\n')[1].split(':vs2022\n')[0]
assert 'call scripts\\build-windows.bat %target%' in menu
for target in ("msys2", "vs2022"):
    assert f'set "target={target}"' in menu

with tempfile.TemporaryDirectory(prefix="TSC Windows ", dir=os.environ["TMPDIR"]) as tmp:
    work = Path(tmp)
    build = work / "tsc/build"
    build.mkdir(parents=True)
    tools = work / "bin"
    tools.mkdir()
    log = work / "commands"
    for tool in ("git", "ruby", "pacman", "cmake", "cpack", "nproc"):
        stub = tools / tool
        stub.write_text("""#!/bin/sh
echo "${0##*/} $*" >> "$LOG"
if [ "${0##*/} $1" = "$FAIL" ]; then exit 17; fi
if [ "${0##*/}" = nproc ]; then echo 2; fi
""")
        stub.chmod(0o755)
    env = dict(os.environ, PATH=str(tools) + os.pathsep + os.environ["PATH"], LOG=str(log))
    for target in ("msys2", "vs2022"):
        subprocess.run(["bash", root / "scripts/windows-packages.sh", target],
                       cwd=work, env=env, check=True)
        assert ("mingw-w64-ucrt-x86_64-sdl3" in log.read_text()) == (target == "msys2")
        packages = log.read_text().splitlines()[0].split()
        assert "mingw-w64-ucrt-x86_64-pkgconf" in packages
        assert "mingw-w64-ucrt-x86_64-nsis" not in packages
        assert ("mingw-w64-ucrt-x86_64-sfml" in packages) == (target == "msys2")
        log.unlink()
    for failure in ("cmake --build", ""):
        result = subprocess.run(["bash", root / "scripts/windows-msys2.sh"],
                                cwd=work, env=dict(env, FAIL=failure))
        assert result.returncode == (17 if failure else 0)
        commands = log.read_text()
        assert f"-DCMAKE_INSTALL_PREFIX={build}/stage" in commands
        if failure:
            assert "cpack" not in commands
        else:
            assert "cmake --install" not in commands and "cpack" not in commands
        log.unlink()

    with patch.dict(os.environ, LOCALAPPDATA=tmp, MSYS2_ROOT=tmp, SystemRoot=tmp):
        vs = runpy.run_path(str(root / "scripts/windows-vs.py"))["main"]
        # glibmm 2.66.10 fixes the two Gio class conflicts with GLib 2.90
        # while retaining the glibmm-2.4 ABI required by libxml++.
        version, = [v for name, v, _ in vs.__globals__["SOURCES"] if name == "glibmm"]
        major, minor, patchlevel = map(int, version.split("."))
        assert (major, minor) == (2, 66) and patchlevel >= 10
        # Reproduce a dependency failure before CMake writes its cache.
        with patch.dict(vs.__globals__, BUILD=build):
            try:
                vs.__globals__["run"](sys.executable, "-c",
                                      "import sys; print('port failed', file=sys.stderr); sys.exit(17)",
                                      cwd=work)
            except subprocess.CalledProcessError as error:
                assert error.returncode == 17
            else:
                raise AssertionError("Expected failed dependency to stop the build")
            assert (build / "build.log").read_text().endswith("port failed\n")
        calls = []

        def record(*args, **kwargs):
            calls.append(args)

        ports = vs.__globals__["install_ports"]
        pkgdir = work / "ucrt64/bin"
        pkgdir.mkdir(parents=True)
        (work / "vcpkg.exe").touch()
        with patch.dict(os.environ, VSINSTALLDIR=tmp, VCPKG_KEEP_ENV_VARS="EXISTING"), \
                patch.dict(vs.__globals__, VCPKG=work, run=lambda *a, **kw: calls.append((a, kw))):
            try:
                ports()
            except SystemExit as error:
                assert "pkgconf" in str(error)
            else:
                raise AssertionError("Missing pkgconf should stop before vcpkg runs")
            assert not calls
            for name in ("pkgconf.exe", "pkg-config.exe"):
                tool = pkgdir / name
                tool.touch()
                ports()
                assert calls[-2][0] == (tool, "--version")
                args, options = calls[-1]
                assert args[:2] == (work / "vcpkg.exe", "install")
                assert options["env"]["PKG_CONFIG"] == tool.as_posix()
                assert options["env"]["VCPKG_KEEP_ENV_VARS"] == "EXISTING;PKG_CONFIG"
        # An existing checkout with retired MSYS2 archives must not be reused.
        old = work / "TSC/vcpkg-2025.04.09"
        old.mkdir(parents=True)
        old.joinpath("vcpkg.exe").touch()
        calls.clear()
        with patch.dict(os.environ, VSINSTALLDIR=tmp), patch.dict(vs.__globals__, run=record):
            ports()
        clone = calls[1]
        assert clone[:2] == ("git", "clone")
        tag = clone[clone.index("--branch") + 1]
        checkout = work / "TSC" / f"vcpkg-{tag}"
        assert clone[-1] == checkout and checkout != old
        assert calls[-1][0] == checkout / "vcpkg.exe"
        assert old.joinpath("vcpkg.exe").is_file()
        calls.clear()
        with patch.dict(vs.__globals__, BUILD=build, run=record,
                        install_ports=lambda: None, install_xml=lambda: None):
            vs()
        assert "Visual Studio 17 2022" in calls[0]
        assert f"-DCMAKE_INSTALL_PREFIX={build.as_posix()}/stage" in calls[0]
        # The launcher reads the second prefix from the existing CMake cache.
        prefix_arg, = [a for a in calls[0] if a.startswith("-DCMAKE_PREFIX_PATH=")]
        xml, vcpkg = prefix_arg.split("=", 1)[1].split(";")
        assert Path(vcpkg) == vs.__globals__["PREFIX"]
        assert Path(xml) == vs.__globals__["XML"]
        assert calls[-1] == ("cmake", "--build", ".", "--config", "Release", "--parallel")
        assert all("--install" not in c for c in calls)
        assert all(c[0] != "cpack" for c in calls)
package = launcher.split("\n:package\n")[1]
assert "call :clean" not in package and "--build" not in package
assert r"stage\bin" not in package
assert r"tsc\build\Release\tsc.exe" in package
assert "cmake --install . --config Release" in package.split("\n:install\n")[1]
assert r"call scripts\build-windows.bat install" in menu
play = menu.split("\n:play\n")[1].split("\n:vs2022\n")[0]
assert r"Release\tsc.exe" in play and "stage" not in play
assert r'set "game_dir=tsc\build\Release"' in play and r'.\tsc.exe' in play
assert r'TSC_DATA_DIR=%~dp0tsc\data' in play and r'tsc\build\xml\bin' in play
assert r'TSC_TRANSLATION_DIR=%~dp0tsc\build\translations' in play.split(':launch\n')[1]
assert 'findstr /b /c:"CMAKE_PREFIX_PATH:"' in play
assert 'tokens=2,* delims==;' in play and 'vcpkg_bin=%%B/bin' in play
assert r'xml\bin;%vcpkg_bin:/=\%;%PATH%' in play
assert "debug/bin" not in play
assert "cpack -C Release -G %~2" in package
assert "check-windows-package.sh" in package
for command in ("package-nsis", "package-7z"):
    assert command in menu
print("Windows local build command checks passed")
