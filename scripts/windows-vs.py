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
VCPKG = Path(os.environ["LOCALAPPDATA"]) / "TSC/vcpkg-2025.04.09"
TRIPLET = "x64-windows"
PREFIX = VCPKG / "installed" / TRIPLET
XML = BUILD / "xml"
# TSC needs the Glib::ustring API. Current vcpkg libxmlpp uses the 5.x ABI.
SOURCES = [
    ("libsigc++", "2.12.1", "a9dbee323351d109b7aee074a9cb89ca3e7bcf8ad8edef1851f4cf359bd50843"),
    ("glibmm", "2.66.8", "64f11d3b95a24e2a8d4166ecff518730f79ecc27222ef41faf7c7e0340fc9329"),
    ("libxml++", "2.42.3", "74b95302e24dbebc56e97048e86ad0a4121fc82a43e58d381fbe1d380e8eba04"),
]


def run(*args, cwd=BUILD, **kwargs):
    subprocess.run(args, cwd=cwd, check=True, **kwargs)


def install_ports():
    if not VCPKG.exists():
        VCPKG.parent.mkdir(parents=True, exist_ok=True)
        run("git", "clone", "--depth", "1", "--branch", "2025.04.09",
            "https://github.com/microsoft/vcpkg.git", VCPKG)
    os.environ["VCPKG_ROOT"] = str(VCPKG)
    os.environ["VCPKG_VISUAL_STUDIO_PATH"] = os.environ["VSINSTALLDIR"].rstrip("\\")
    if not (VCPKG / "vcpkg.exe").exists():
        run("cmd", "/c", "bootstrap-vcpkg.bat", "-disableMetrics", cwd=VCPKG)
    run(VCPKG / "vcpkg.exe", "install", "--triplet", TRIPLET, "sfml",
        "boost-algorithm", "boost-pool", "boost-filesystem", "boost-chrono", "boost-thread", "boost-asio",
        "glew", "glm", "freetype", "expat", "libpng", "openssl", "libxml2",
        "glib", "gettext-libintl", "libiconv", cwd=VCPKG)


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
    for generator in ("NSIS", "7Z"):
        run("cpack", "-C", "Release", "-G", generator)
    archive, = BUILD.glob("*.7z")
    smoke = BUILD / "package-check"
    smoke.mkdir()
    run("cmake", "-E", "tar", "xf", archive, cwd=smoke)
    game, = smoke.rglob("tsc.exe")
    env = os.environ.copy()
    env.pop("TSC_DATA_DIR", None)
    env["PATH"] = str(Path(env["SystemRoot"]) / "System32")
    run(game, "--print-paths", env=env)


if __name__ == "__main__":
    main()
