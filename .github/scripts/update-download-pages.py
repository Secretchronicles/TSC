#!/usr/bin/env python3
#
# update-download-pages.py <tag> <website-root>
#
# Refresh one release's rows in the four localized platform download tables.
# Other releases and installation instructions are preserved.
#
# The repository gh reads is $GH_REPO, defaulting to Secretchronicles/TSC.

import os, re, sys, json, subprocess, tempfile, html

REPO = os.environ.get("GH_REPO", "Secretchronicles/TSC")
LANGS = ("en", "es", "fi", "de")

# CPU labels, kept technical (the existing tables leave these in English).
CPU = {
    "amd64": "amd64 (64-bit x86)", "arm64": "arm64 (64-bit ARM)",
    "armhf": "armhf (32-bit ARM)", "ppc64el": "ppc64el (PowerPC)",
    "riscv64": "riscv64 (RISC-V)", "s390x": "s390x (IBM Z)",
    "i386": "i386 (32-bit x86)", "x86_64": "64-bit x86", "aarch64": "64-bit ARM",
    "win64": "64-bit x86", "win32": "32-bit x86", "windows": "32/64-bit x86",
    "all": "all",
}

# Debian/Ubuntu distribution code name -> shown platform name.
DISTRO = {
    "resolute": "Ubuntu 26.04 Resolute Raccoon",
    "forky": "Debian 14 Forky",
    "noble": "Ubuntu 24.04 Noble Numbat",
    "jammy": "Ubuntu 22.04 Jammy Jellyfish",
    "bookworm": "Debian 12 Bookworm",
    "bullseye": "Debian 11 Bullseye",
    "trixie": "Debian 13 Trixie",
    "sid": "Debian Sid Unstable",
}

L = {
    "en": dict(summary="Checksums", p_linux="Any Linux distribution",
               p_flatpak="Any distribution with Flatpak", p_win="Windows (64-bit)",
               p_win32="Windows (32-bit)", p_data="Shared data package", all_cpu="all"),
    "fi": dict(summary="Tarkistussummat", p_linux="Mikä tahansa Linux-jakelu",
               p_flatpak="Mikä tahansa jakelu, jossa on Flatpak", p_win="Windows (64-bittinen)",
               p_win32="Windows (32-bittinen)", p_data="Jaettu datapaketti", all_cpu="kaikki"),
    "es": dict(summary="Sumas de verificación", p_linux="Cualquier distribución de Linux",
               p_flatpak="Cualquier distribución con Flatpak", p_win="Windows (64 bits)",
               p_win32="Windows (32 bits)", p_data="Paquete de datos compartido", all_cpu="todas"),
    "de": dict(summary="Prüfsummen", p_linux="Beliebige Linux-Distribution",
               p_flatpak="Beliebige Distribution mit Flatpak", p_win="Windows (64 Bit)",
               p_win32="Windows (32 Bit)", p_data="Gemeinsames Datenpaket", all_cpu="alle"),
}

PLATFORMS = ("windows", "mac", "raspi", "appimage", "flatpak", "data", "ubuntu", "debian", "source")
SECTION_RE = re.compile(
    r'(<!-- TSC-DOWNLOADS:([a-z]+):START -->\n)(.*?)(<!-- TSC-DOWNLOADS:\2:END -->)', re.S)
ROW_RE = re.compile(r'^  <tr>\s*<td>([^<]+)</td>.*?</tr>\n', re.M | re.S)
RELEASE_RE = re.compile(r'/releases/download/([^/]+)/')


def gh_json(tag):
    out = subprocess.run(
        ["gh", "release", "view", tag, "--repo", REPO,
         "--json", "assets"],
        check=True, capture_output=True, text=True).stdout
    return json.loads(out)


def download_sums(tag, into):
    # Only the small checksum text files, never the binaries.
    subprocess.run(
        ["gh", "release", "download", tag, "--repo", REPO,
         "--pattern", "*.md5sum", "--pattern", "*.sha256sum",
         "--dir", into, "--clobber"],
        check=False, capture_output=True, text=True)
    md5, sha = {}, {}
    for fn in os.listdir(into):
        path = os.path.join(into, fn)
        try:
            line = open(path, encoding="utf-8").read().strip().split("\n")[0]
        except OSError:
            continue
        parts = line.split()
        if len(parts) < 2:
            continue
        digest = parts[0]
        target = os.path.basename(parts[-1].lstrip("*"))
        if fn == target + ".md5sum" and re.fullmatch(r"[a-fA-F0-9]{32}", digest):
            md5[target] = digest
        elif fn == target + ".sha256sum" and re.fullmatch(r"[a-fA-F0-9]{64}", digest):
            sha[target] = digest
    return md5, sha


def classify(name, version):
    # Returns (category, package key) or None to skip.
    if name == "TSC-%s.tar.gz" % version:
        return ("source", "")
    prefix = "TSC-%s-" % version
    if not name.startswith(prefix):
        # build-script zips, config, and anything unversioned: not a download.
        return None
    rest = name[len(prefix):]
    if rest.endswith(".AppImage"):
        return ("appimage", rest[:-len(".AppImage")])
    if rest.endswith(".flatpak"):
        return ("flatpak", rest[:-len(".flatpak")])
    if rest == "data-all.deb":
        return ("data", "all")
    if rest.endswith(".deb"):
        return ("deb", rest[:-len(".deb")])  # <distro>-<arch>
    if rest.endswith((".exe", ".7z")) and rest.startswith("win"):
        return ("windows", rest)  # keep win64.exe / win64.7z whole
    if rest.endswith(".dmg"):
        return ("mac", rest[:-len(".dmg")])
    return None


def checksum_cell(t, base_url, name, md5, sha):
    m, s = md5.get(name), sha.get(name)
    if not m and not s:
        return "    <td>&nbsp;</td>"
    body = []
    if m:
        body.append('    <a href="%s%s.md5sum">MD5</a><br /><code>%s</code>' % (base_url, name, m))
    if s:
        body.append('    <a href="%s%s.sha256sum">SHA256</a><br /><code>%s</code>' % (base_url, name, s))
    return ("    <td>\n    <details>\n    <summary>%s</summary>\n\n%s\n    </details>\n  </td>"
            % (t["summary"], "<br />\n".join(body)))


def row(t, base_url, version, platform, cpu, name, md5, sha):
    return ("  <tr>\n"
            "    <td>%s</td>\n"
            "    <td>%s</td>\n"
            "    <td>%s</td>\n"
            "    <td><a href=\"%s%s\">%s</a></td>\n"
            "%s\n"
            "  </tr>" % (version, platform, cpu, base_url, name, name,
                         checksum_cell(t, base_url, name, md5, sha)))


# One order that reads naturally in BOTH an AppImage table (x86_64, aarch64,
# armhf) and a .deb table (amd64, arm64, armhf, ...): 64-bit x86 first, then
# 64-bit ARM, then 32-bit ARM, then the less common ones. The two naming schemes
# never share a table, so interleaving x86_64/amd64 and aarch64/arm64 is fine.
ARCH_ORDER = ["x86_64", "amd64", "aarch64", "arm64", "armhf", "ppc64el",
              "riscv64", "s390x", "i386"]


def arch_key(a):
    return ARCH_ORDER.index(a) if a in ARCH_ORDER else len(ARCH_ORDER)


# The AppImage that runs on glibc 2.35 and newer is TSC-<version>-<arch>.AppImage; the same file is
# also published as TSC-<version>-raspberrypios-<arch>.AppImage (AppImage.yml).
APPIMAGE_DISTROS = [("raspberrypios", "Raspberry Pi OS")]


def split_appimage(key):
    # "ubuntu2610-aarch64" -> ("ubuntu2610", "aarch64"); "x86_64" -> ("", "x86_64")
    for distro, _ in APPIMAGE_DISTROS:
        if key.startswith(distro + "-"):
            return distro, key[len(distro) + 1:]
    return "", key


def cpu_label(key, lang="en"):
    distro, arch = split_appimage(key)
    label = CPU.get(arch, arch)
    label = label.replace("-bit ", {"de": "-Bit-", "es": " bits ", "fi": "-bittinen "}.get(lang, "-bit "))
    names = dict(APPIMAGE_DISTROS)
    return "%s - %s" % (names[distro], label) if distro in names else label


def build_rows(lang, version, assets, md5, sha, base_url):
    t = L[lang]
    rows = {platform: [] for platform in PLATFORMS}
    for asset in sorted(assets):
        package = classify(asset, version)
        if not package:
            continue
        category, key = package
        cpu = cpu_label(key, lang)
        order = arch_key(key)
        if category == "appimage":
            distro, arch = split_appimage(key)
            if distro == "raspberrypios":
                category = "raspi"
                platform = "Raspberry Pi OS (AppImage)"
                cpu = cpu_label(arch, lang)
            else:
                platform = t["p_linux"]
            order = arch_key(arch)
        elif category == "flatpak":
            platform = t["p_flatpak"]
        elif category == "windows":
            platform = t["p_win32"] if key.startswith("win32") else t["p_win"]
            cpu = cpu_label("win32" if key.startswith("win32") else
                            "windows" if key.startswith("windows.") else "win64", lang)
            order = 0 if key.endswith(".exe") else 1
        elif category == "mac":
            platform, cpu = "macOS", key.replace("-", " ")
            native = re.fullmatch(r"macos(\d+)-(arm64|x86_64)", key)
            if native:
                platform, cpu = "macOS " + native[1], native[2]
            elif key == "macos-universal":
                cpu = "Universal (arm64 + x86_64)"
        elif category == "deb":
            distro, _, arch = key.rpartition("-")
            if distro in ("raspi", "raspberrypios") or key == "armhf":
                category, platform = "raspi", "Raspberry Pi OS"
            elif not distro:
                category, platform = "ubuntu", "Ubuntu / Linux Mint"
            else:
                platform = DISTRO.get(distro, distro.capitalize())
                category = "ubuntu" if platform.startswith("Ubuntu") else "debian"
            cpu, order = cpu_label(arch, lang), arch_key(arch)
        elif category == "source":
            platform, cpu = {"en": "Source code", "fi": "Lähdekoodi",
                             "es": "Código fuente", "de": "Quellcode"}[lang], ""
        else:
            platform, cpu = t["p_data"], t["all_cpu"]
        rows[category].append((order, row(t, base_url, version, platform, cpu, asset, md5, sha)))
    return {platform: [text for _, text in sorted(entries, key=lambda entry: entry[0])]
            for platform, entries in rows.items()}


def version_key(version):
    match = re.fullmatch(r'v?(\d+)\.(\d+)\.(\d+)(?:[-.+]([a-z]+)[.-]?(\d*)?)?', version)
    if not match:
        return (0, 0, 0, 0, 0)
    major, minor, patch, stage, number = match.groups()
    rank = {"git": 0, "dev": 0, "alpha": 1, "beta": 2, "rc": 3, None: 4}
    return (int(major), int(minor), int(patch), rank.get(stage, 0), int(number or 0))


def refresh_tables(page, tag, rows):
    sections = list(SECTION_RE.finditer(page))
    if [section[2] for section in sections] != list(PLATFORMS):
        raise SystemExit("download tables are missing or out of platform order")

    def refresh(section):
        blocks = list(ROW_RE.finditer(section[3]))
        if "".join(block[0] for block in blocks) != section[3]:
            raise SystemExit("unexpected content in the %s download table" % section[2])
        existing = []
        previous = {}
        for block in blocks:
            text = block[0].rstrip("\n")
            link = RELEASE_RE.search(text)
            if not link or link[1] != tag:
                existing.append((block[1], text))
            else:
                previous[text.split('href="', 1)[1].split('"', 1)[0]] = text
        added = []
        for text in rows[section[2]]:
            url = text.split('href="', 1)[1].split('"', 1)[0]
            old = previous.get(url)
            if old and "<td>&nbsp;</td>" in text:
                text = old
            added.append((tag.removeprefix("v"), text))
        ordered = sorted(added + existing, key=lambda entry: version_key(entry[0]), reverse=True)
        return section[1] + "".join(text + "\n" for _, text in ordered) + section[4]

    return SECTION_RE.sub(refresh, page)


def update_repository_links(page, assets, base_url, version):
    def can_update(match):
        previous = RELEASE_RE.search(match[0])
        return not previous or version_key(previous[1]) <= version_key(version)

    if {"Packages.gz", "Release"} <= set(assets):
        page = re.sub(
            r"(deb \[trusted=yes\] )(?:https://secretchronicles\.org/apt/?|"
            r"https://github\.com/Secretchronicles/TSC/releases/download/[^/\s]+/?) (\./)",
            lambda match: match[1] + base_url + " " + match[2] if can_update(match) else match[0], page,
        )

    for asset in assets:
        match = re.fullmatch(r"TSC-" + re.escape(version) + r"-((?:[^/\s]+-)?(?:x86_64|aarch64|armhf))\.AppImage", asset)
        if not match:
            continue
        arch = match[1]
        stable = "TSC-" + arch + ".AppImage"
        prior = (r"https://github\.com/Secretchronicles/TSC/releases/download/[^/\s]+/"
                 r"TSC-[^/\s]+-" + re.escape(arch) + r"\.AppImage")
        page = re.sub(
            r"wget (?:-O " + re.escape(stable) + r" )?(?:https://secretchronicles\.org/appimage/"
            + re.escape(stable) + "|" + prior + r")(?=\s|<|$)",
            lambda match: "wget -O " + stable + " " + base_url + asset if can_update(match) else match[0], page,
        )
    return page


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: update-download-pages.py <tag> <website-root>")
    tag, root = sys.argv[1], sys.argv[2]
    version = tag[1:] if tag.startswith("v") else tag
    base_url = "https://github.com/%s/releases/download/%s/" % (REPO, tag)

    meta = gh_json(tag)
    assets = [a["name"] for a in meta.get("assets", [])]
    if not any(classify(name, version) for name in assets):
        print("No downloadable packages for %s; leaving the download tables unchanged." % tag)
        return

    with tempfile.TemporaryDirectory() as tmp:
        md5, sha = download_sums(tag, tmp)

    changed = []
    for lang in LANGS:
        path = os.path.join(root, lang, "download", "index.html")
        if not os.path.exists(path):
            print("skip (missing): %s" % path)
            continue
        text = open(path, encoding="utf-8").read()
        rows = build_rows(lang, version, assets, md5, sha, base_url)
        new = update_repository_links(refresh_tables(text, tag, rows), assets, base_url, version)
        if new != text:
            open(path, "w", encoding="utf-8").write(new)
            changed.append(path)
            print("updated %s" % path)
        else:
            print("unchanged %s" % path)
    print("Done: %d file(s) changed for %s." % (len(changed), tag))


if __name__ == "__main__":
    main()
