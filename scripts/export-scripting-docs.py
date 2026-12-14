#!/usr/bin/env python3
"""Refresh the static website's localized scripting indexes and API reference."""

import argparse
from html import escape, unescape
from html.parser import HTMLParser
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import unquote, urlsplit


TSC = Path(__file__).resolve().parents[1]
START = "<!-- BEGIN GENERATED SCRIPTING API -->"
END = "<!-- END GENERATED SCRIPTING API -->"
REFERENCE = Path("en/documentation/reference")
MANIFEST = ".tsc-scriptdocs"
LABELS = {
    "en": ("API reference", "Core API", "Standard Scripting Library (SSL)"),
    "fi": ("Rajapintaviite", "Ydinrajapinta", "Skriptauksen vakiokirjasto (SSL)"),
    "es": ("Referencia de la API", "API básica", "Biblioteca estándar de scripts (SSL)"),
    "de": ("API-Referenz", "Kern-API", "Standard-Skriptbibliothek (SSL)"),
}


class ReferencePage(HTMLParser):
    def __init__(self, path):
        super().__init__()
        self.links = []
        self.anchors = set()
        self.feed(path.read_text(encoding="utf-8"))

    def handle_starttag(self, tag, attributes):
        attributes = dict(attributes)
        for key in ("href", "src"):
            if attributes.get(key):
                self.links.append(attributes[key])
        self.anchors.update(attributes[key] for key in ("id", "name") if attributes.get(key))


def validate_reference(directory):
    pages = {path: ReferencePage(path) for path in directory.rglob("*.html")}
    for section in ("core", "ssl"):
        if directory / section / "index.html" not in pages:
            raise ValueError(f"{section} index is missing from scrdg output")
    for path, page in pages.items():
        for link in page.links:
            target = urlsplit(link)
            if target.scheme or target.netloc:
                continue
            linked = (path.parent / unquote(target.path)).resolve() if target.path else path
            if (not linked.is_file() or
                    (target.fragment and linked in pages and unquote(target.fragment) not in pages[linked].anchors)):
                raise ValueError(f"Broken reference in {path.relative_to(directory)}: {link}")


def section_index(directory, section, label, lang):
    entries = []
    for path in (directory / section).glob("*.html"):
        if path.name == "index.html":
            continue
        title = re.search(r"<title>(?:Class|Module) (.+?)</title>", path.read_text(encoding="utf-8"))
        if not title:
            raise ValueError(f"Class or module title missing in {path.name}")
        entries.append((unescape(title[1]), path.name))
    prefix = f"/{REFERENCE}/{section}/"
    language = ' hreflang="en"' if lang != "en" else ""
    lines = [f'<details><summary>{escape(label)} ({len(entries)})</summary>',
             f'<p><a href="{prefix}index.html"{language}>{escape(label)}</a></p>', '<ul>']
    lines.extend(f'<li><a href="{prefix}{escape(name)}" lang="en"{language}><code>{escape(title)}</code></a></li>'
                 for title, name in sorted(entries, key=lambda entry: entry[0].casefold()))
    lines.extend(("</ul>", "</details>"))
    return "\n".join(lines)


def render_indexes(site, reference):
    pages = {}
    for lang, (reference_label, core_label, ssl_label) in LABELS.items():
        path = site / lang / "documentation/index.html"
        contents = path.read_text(encoding="utf-8")
        if contents.count(START) != 1 or contents.count(END) != 1 or contents.index(END) < contents.index(START):
            raise ValueError(f"{path}: expected one generated API section")
        before, _, remaining = contents.partition(START)
        _, _, after = remaining.partition(END)
        body = "\n".join([
            START,
            f'<section aria-labelledby="api-reference"><h2 id="api-reference">{reference_label}</h2>',
            section_index(reference, "core", core_label, lang),
            section_index(reference, "ssl", ssl_label, lang),
            "</section>",
            END,
        ])
        pages[path] = before + body + after
    return pages


def tsc_version():
    cmake = (TSC / "tsc/CMakeLists.txt").read_text(encoding="utf-8")
    fields = dict(re.findall(r'set\(TSC_VERSION_(MAJOR|MINOR|PATCH|POSTFIX)\s+"?([^"\s)]*)"?\)', cmake))
    return ".".join(fields[field] for field in ("MAJOR", "MINOR", "PATCH")) + fields.get("POSTFIX", "")


def snapshot(directory):
    return {path.relative_to(directory): path.read_bytes() for path in directory.rglob("*") if path.is_file()}


def update_website(site, generator, check):
    revision = subprocess.check_output(["git", "-C", TSC, "rev-parse", "HEAD"], text=True).strip()
    with TemporaryDirectory(prefix="tsc-scriptdocs-") as scratch:
        reference = Path(scratch).resolve() / "reference"
        subprocess.run([generator, reference, TSC / "tsc", tsc_version(), revision], check=True)
        validate_reference(reference)
        pages = render_indexes(site, reference)
        destination = site / REFERENCE
        (reference / MANIFEST).write_text(revision + "\n", encoding="utf-8")
        previous = snapshot(destination)
        generated = snapshot(reference)
        if check:
            if previous != generated or any(path.read_text(encoding="utf-8") != html for path, html in pages.items()):
                raise ValueError("The website scripting documentation is out of date")
            return

        if destination.exists() and not (destination / MANIFEST).is_file():
            raise ValueError(f"Refusing to overwrite an unmanaged reference directory: {destination}")
        shutil.copytree(reference, destination, dirs_exist_ok=True)
        for obsolete in previous.keys() - generated.keys():
            (destination / obsolete).unlink()
        for path, html in pages.items():
            path.write_text(html, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("website", type=Path, help="path to the secretchronicles.github.io checkout")
    parser.add_argument("--generator", type=Path, default=TSC / "tsc/build/scrdg",
                        help="path to scrdg built from this checkout")
    parser.add_argument("--check", action="store_true", help="verify the website without writing files")
    args = parser.parse_args()
    try:
        update_website(args.website.resolve(), args.generator.resolve(), args.check)
    except (OSError, KeyError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
