"""Check both local build paths without installing packages or touching tsc/build."""
import os
from pathlib import Path
import runpy
import subprocess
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
for section in (5, 6, 7):
    assert f"call :bash --menu {section}" in menu
assert "call :bash test" in menu
assert r'bin\tsc.exe' in menu.split(':play\n')[1].split(':vs2022\n')[0]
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
    smoke = work / ".github/scripts/check-windows-package.sh"
    smoke.parent.mkdir(parents=True)
    smoke.write_text('echo checked >> "$LOG"\n')
    env = dict(os.environ, PATH=str(tools) + os.pathsep + os.environ["PATH"], LOG=str(log))
    for target in ("msys2", "vs2022"):
        subprocess.run(["bash", root / "scripts/windows-packages.sh", target],
                       cwd=work, env=env, check=True)
        packages = log.read_text().splitlines()[0].split()
        assert "mingw-w64-ucrt-x86_64-nsis" in packages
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
            assert commands.endswith("cmake --install .\ncpack -G NSIS\ncpack -G 7Z\nchecked\n")
        log.unlink()

    with patch.dict(os.environ, LOCALAPPDATA=tmp, MSYS2_ROOT=tmp, SystemRoot=tmp):
        vs = runpy.run_path(str(root / "scripts/windows-vs.py"))["main"]
        calls = []

        def record(*args, **kwargs):
            calls.append(args)
            if args[:3] == ("cmake", "-E", "tar"):
                (kwargs["cwd"] / "tsc.exe").touch()

        (build / "package.7z").touch()
        with patch.dict(vs.__globals__, BUILD=build, run=record,
                        install_ports=lambda: None, install_xml=lambda: None):
            vs()
        assert "Visual Studio 17 2022" in calls[0]
        assert f"-DCMAKE_INSTALL_PREFIX={build.as_posix()}/stage" in calls[0]
        assert [c[-1] for c in calls if c[0] == "cpack"] == ["NSIS", "7Z"]
        assert calls[-1][-1] == "--print-paths"
print("Windows local build command checks passed")
