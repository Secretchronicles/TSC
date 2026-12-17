"""Build the x64 Release game in a VS 2022 developer command prompt."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tsc/build"
# Keep the package manager outside the clean build. Its binary cache is reusable.
# Upgrade the checkout and its cached ports together when MSYS2 retires archives.
VCPKG_TAG = "2026.10.16"
VCPKG = Path(os.environ["LOCALAPPDATA"]) / "TSC" / f"vcpkg-{VCPKG_TAG}"
TRIPLET = "x64-windows"
PREFIX = VCPKG / "installed" / TRIPLET
XML = BUILD / "xml"
# TSC needs the Glib::ustring API. Current vcpkg libxmlpp uses the 5.x ABI.
SOURCES = [
    ("libsigc++", "2.12.1", "a9dbee323351d109b7aee074a9cb89ca3e7bcf8ad8edef1851f4cf359bd50843"),
    # GLib 2.89.2 made GEmblem and GDBusActionGroup final. Earlier
    # glibmm 2.66 releases redeclare their class types (MSVC C2371).
    ("glibmm", "2.66.10", "2b61780203aed98e701d3ea57c8f353e7c8ada9706a79be782f6c5153dd035c0"),
    ("libxml++", "2.42.3", "74b95302e24dbebc56e97048e86ad0a4121fc82a43e58d381fbe1d380e8eba04"),
]


def run(*args, cwd=BUILD, **kwargs):
    # Keep diagnostics even if vcpkg fails before CMake creates its cache.
    with (BUILD / "build.log").open("ab") as log:
        log.write(("\n> " + subprocess.list2cmdline(args) + "\n").encode())
        log.flush()
        with subprocess.Popen(args, cwd=cwd, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, **kwargs) as process:
            for line in process.stdout:
                log.write(line)
                sys.stdout.buffer.write(line)
                sys.stdout.buffer.flush()
            if process.wait():
                raise subprocess.CalledProcessError(process.returncode, args)


def install_ports():
    # The pinned vcpkg otherwise downloads a separate, version-specific
    # MSYS2 pkgconf archive. Pass just the tool through its clean build
    # environment so MSVC does not pick up MinGW libraries from PATH.
    tools = Path(os.environ["MSYS2_ROOT"]) / "ucrt64/bin"
    for name in ("pkg-config.exe", "pkgconf.exe"):
        tool = tools / name
        if tool.is_file():
            break
    else:
        raise SystemExit(f"Missing pkg-config in {tools}. Install mingw-w64-ucrt-x86_64-pkgconf.")
    run(tool, "--version")
    env = os.environ.copy()
    env["PKG_CONFIG"] = tool.as_posix()
    keep = env.get("VCPKG_KEEP_ENV_VARS", "").split(";")
    if "PKG_CONFIG" not in keep:
        keep.append("PKG_CONFIG")
    env["VCPKG_KEEP_ENV_VARS"] = ";".join(filter(None, keep))

    if not VCPKG.exists():
        VCPKG.parent.mkdir(parents=True, exist_ok=True)
        run("git", "clone", "--depth", "1", "--branch", VCPKG_TAG,
            "https://github.com/microsoft/vcpkg.git", VCPKG)
    os.environ["VCPKG_ROOT"] = env["VCPKG_ROOT"] = str(VCPKG)
    env["VCPKG_VISUAL_STUDIO_PATH"] = os.environ["VSINSTALLDIR"].rstrip("\\")
    if not (VCPKG / "vcpkg.exe").exists():
        run("cmd", "/c", "bootstrap-vcpkg.bat", "-disableMetrics", cwd=VCPKG)
    run(VCPKG / "vcpkg.exe", "install", "--triplet", TRIPLET, "sfml",
        "boost-algorithm", "boost-pool", "boost-filesystem", "boost-chrono", "boost-thread", "boost-asio",
        "glew", "glm", "freetype", "expat", "libpng", "openssl", "libxml2",
        "glib", "gettext-libintl", "libiconv", cwd=VCPKG, env=env)


def install_xml():
    run(sys.executable, "-m", "venv", "tools")
    python = BUILD / "tools/Scripts/python.exe"
    run(python, "-m", "pip", "install", "meson==1.7.2")
    os.environ["PATH"] = str(python.parent) + os.pathsep + os.environ["PATH"]
    os.environ.update(CC="cl", CXX="cl", PKG_CONFIG_PATH="",
                      PKG_CONFIG_LIBDIR=os.pathsep.join(str(p / "lib/pkgconfig")
                                                       for p in (XML, PREFIX)))
    for name, version, digest in SOURCES:
        source = f"{name}-{version}"
        archive = BUILD / f"{source}.tar.xz"
        url = f"https://download.gnome.org/sources/{name}/{version.rsplit('.', 1)[0]}/{archive.name}"
        urllib.request.urlretrieve(url, archive)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Unexpected checksum for {archive}")
        with tarfile.open(archive) as tar:
            tar.extractall(BUILD, filter="data")
        options = ["-Dbuild-examples=false", "-Dbuild-documentation=false"]
        if name != "libsigc++":
            options.append("-Dmsvc14x-parallel-installable=false")
        if name != "glibmm":
            options.append("-Dbuild-tests=false")
        meson = [python, "-m", "mesonbuild.mesonmain"]
        run(*meson, "setup", source + "-build", source, "--prefix", XML,
            "--libdir", "lib", "--buildtype", "release", "--wrap-mode", "nodownload", *options)
        run(*meson, "install", "-C", source + "-build")


def main():
    message = f"Preparing Visual Studio dependencies. Build directory: {BUILD}"
    print(message, flush=True)
    (BUILD / "build.log").write_text(message + "\n", encoding="utf-8")
    install_ports()
    msys = Path(os.environ["MSYS2_ROOT"])
    os.environ["PATH"] = os.pathsep.join(map(str, [
        XML / "bin", PREFIX / "bin", os.environ["PATH"], msys / "ucrt64/bin", msys / "usr/bin"]))
    install_xml()
    run("cmake", "-S", "..", "-B", ".", "-G", "Visual Studio 17 2022", "-A", "x64",
        f"-DCMAKE_TOOLCHAIN_FILE={VCPKG.as_posix()}/scripts/buildsystems/vcpkg.cmake",
        f"-DVCPKG_TARGET_TRIPLET={TRIPLET}", "-DBoost_USE_STATIC_LIBS=OFF",
        f"-DCMAKE_PREFIX_PATH={XML.as_posix()};{PREFIX.as_posix()}",
        "-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON", "-DUSE_LIBXMLPP3=OFF",
        f"-DCMAKE_INSTALL_PREFIX={BUILD.as_posix()}/stage")
    run("cmake", "--build", ".", "--config", "Release", "--parallel")
    run("cmake", "--install", ".", "--config", "Release")


if __name__ == "__main__":
    main()
