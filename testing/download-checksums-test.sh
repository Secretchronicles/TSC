#!/bin/bash
#
# download-checksums-test.sh - the download pages say exactly what the releases
# hold: every file that is there gets its checksums, and a row for a file that is
# not there is removed.
#
# WHY THIS EXISTS. The website's download pages showed download links with an
# empty checksum cell:
#
#   * 2.2.0-beta2, the x86_64 and aarch64 AppImages and win64.exe. The release
#     HAS their .md5sum and .sha256sum - it has had them for a while. The page was
#     written by update-download-pages.py at a moment when it did not, and nothing
#     ever looked again.
#   * 2.1.0, bookworm-arm64.deb and bookworm-s390x.deb. Those rows are in the
#     hand-written stable table, which a beta rewrite never touches - and that
#     release published no checksum files at all.
#
# So the fix is not "rewrite the tables again": it is to walk the PAGES, find the
# holes, and fill each from the best evidence there is - the release's own
# checksum file, another checksum file whose CONTENT names the asset (2.1.0 drops
# the .deb from the name, so the content is what identifies it), or the file
# itself, downloaded and hashed.
#
# AND A ROW FOR A FILE THAT IS NOT THERE IS REMOVED. A download page is a promise
# - here is the file, here is its checksum - and 2.1.0's bookworm-arm64.deb and
# bookworm-s390x.deb are not on the release and cannot be built either: since the
# SFML 3 port a .deb needs a distribution whose archive HAS SFML 3, and bookworm
# does not. A row nobody can download from is worse than no row.
#
# WHAT THIS CHECKS, offline. A fixture page with one row of every kind and a
# stubbed `gh` standing in for the release: a cell filled from a published
# checksum, a cell filled by hashing the file, a legacy <stem>.sha256sum matched
# by its content, a row whose asset is not on the release (removed, and its
# neighbours left intact), --keep-missing leaving that row alone, and a row that
# already has a checksum (never touched). Then the workflow wiring: website.yml
# exists, refreshes tagged tables and is called by both release workflows.
#
# Run: testing/download-checksums-test.sh

set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$here/.."
script="$root/.github/scripts/fill-download-checksums.py"
work="$(mktemp -d "${TMPDIR:-/tmp}/tsc-download-checksums.XXXXXX")"
trap 'rm -rf "$work"' EXIT

passed=0
failed=0
ok()   { echo "  ok   - $1"; passed=$((passed + 1)); }
fail() { echo "  FAIL - $1"; failed=$((failed + 1)); }

echo "===== download pages: the missing checksums are filled in"

if [ -f "$script" ]; then
    ok "fill-download-checksums.py is present"
else
    fail "fill-download-checksums.py is missing"
    echo "===== download pages: $passed passed, $((failed + 1)) failed"
    exit 1
fi

# ── a release, as `gh` would describe it ─────────────────────────────────────
REPO="Secretchronicles/TSC"
rel="$work/release"
mkdir -p "$rel"

# The binary that has to be hashed, and one that is already checksummed.
printf 'pretend appimage payload\n' > "$rel/TSC-2.1.0-bookworm-amd64.deb"
EXPECT_SHA="$(sha256sum "$rel/TSC-2.1.0-bookworm-amd64.deb" | cut -d' ' -f1)"
EXPECT_MD5="$(md5sum "$rel/TSC-2.1.0-bookworm-amd64.deb" | cut -d' ' -f1)"
printf 'pretend appimage\n' > "$rel/TSC-2.2.0-beta2-x86_64.AppImage"
PUB_SHA="1b95963b18307bf57af1ec38083840f1882a399172db92f98e33da0b76fed102"
PUB_MD5="aaaabbbbccccddddeeeeffff00001111"
printf '%s  TSC-2.2.0-beta2-x86_64.AppImage\n' "$PUB_SHA" > "$rel/TSC-2.2.0-beta2-x86_64.AppImage.sha256sum"
printf '%s *TSC-2.2.0-beta2-x86_64.AppImage\n' "$PUB_MD5" > "$rel/TSC-2.2.0-beta2-x86_64.AppImage.md5sum"
# 2.1.0's legacy naming: the .deb is dropped from the checksum file's NAME, and
# only its CONTENT says which file it belongs to.
LEGACY_SHA="cccc1111dddd2222eeee3333ffff4444aaaa5555bbbb6666cccc7777dddd8888"
printf '%s  TSC-2.1.0-bullseye-arm64.deb\n' "$LEGACY_SHA" > "$rel/TSC-2.1.0-bullseye-arm64.sha256sum"
printf 'pretend deb\n' > "$rel/TSC-2.1.0-bullseye-arm64.deb"

# `gh` stand-in: view lists the release's assets, download copies them out.
mkdir -p "$work/bin"
cat > "$work/bin/gh" <<'GH'
#!/bin/bash
# gh release view <tag> --repo R --json assets --jq ...
# gh release download <tag> --repo R [--pattern P]... --dir D --clobber
# gh release upload <tag> FILE... --repo R --clobber
rel="$GH_FAKE_RELEASE"
case "$2" in
  view)
    tag="$3"
    [ -f "$rel/.tags/$tag" ] || exit 1
    if [[ "$*" == *"--jq"* ]]; then
      cat "$rel/.tags/$tag"
    else
      python3 -c 'import json, sys; print(json.dumps({"assets": [{"name": name} for name in sys.stdin.read().splitlines()]}))' < "$rel/.tags/$tag"
    fi
    ;;
  download)
    tag="$3"; dir=""; pats=()
    while [ $# -gt 0 ]; do
      case "$1" in
        --dir) dir="$2"; shift 2 ;;
        --pattern) pats+=("$2"); shift 2 ;;
        *) shift ;;
      esac
    done
    [ -f "$rel/.tags/$tag" ] || exit 1
    found=1
    while read -r n; do
      for p in "${pats[@]}"; do
        case "$n" in $p) [ -f "$rel/$n" ] && cp "$rel/$n" "$dir/$n" && found=0 ;; esac
      done
    done < "$rel/.tags/$tag"
    exit $found
    ;;
  upload)
    tag="$3"; shift 3
    for f in "$@"; do
      case "$f" in --*) continue ;; esac
      [ -f "$f" ] || continue
      cp "$f" "$rel/$(basename "$f")"
      echo "$(basename "$f")" >> "$rel/.tags/$tag"
      echo "uploaded $(basename "$f")"
    done
    ;;
esac
GH
chmod +x "$work/bin/gh"

mkdir -p "$rel/.tags"
cat > "$rel/.tags/v2.2.0-beta2" <<EOF
TSC-2.2.0-beta2-x86_64.AppImage
TSC-2.2.0-beta2-x86_64.AppImage.sha256sum
TSC-2.2.0-beta2-x86_64.AppImage.md5sum
EOF
cat > "$rel/.tags/v2.1.0" <<EOF
TSC-2.1.0-bookworm-amd64.deb
TSC-2.1.0-bullseye-arm64.deb
TSC-2.1.0-bullseye-arm64.sha256sum
EOF

# ── the page, with one row of each kind ──────────────────────────────────────
site="$work/website/en/download"
mkdir -p "$site"
base="https://github.com/Secretchronicles/TSC/releases/download"
cat > "$site/index.html" <<EOF
<html><body>
<table class="downloads">
  <tr><th>Version</th><th>Platform</th><th>CPU</th><th>File</th><th>Checksums</th></tr>
  <tr>
    <td>2.2.0-beta2</td><td>Any Linux</td><td>64-bit x86</td>
    <td><a href="$base/v2.2.0-beta2/TSC-2.2.0-beta2-x86_64.AppImage">TSC-2.2.0-beta2-x86_64.AppImage</a></td>
    <td>&nbsp;</td>
  </tr>
  <tr>
    <td>2.1.0</td><td>Debian 12</td><td>amd64</td>
    <td><a href="$base/v2.1.0/TSC-2.1.0-bookworm-amd64.deb">TSC-2.1.0-bookworm-amd64.deb</a></td>
    <td>&nbsp;</td>
  </tr>
  <tr>
    <td>2.1.0</td><td>Debian 11</td><td>arm64</td>
    <td><a href="$base/v2.1.0/TSC-2.1.0-bullseye-arm64.deb">TSC-2.1.0-bullseye-arm64.deb</a></td>
    <td>&nbsp;</td>
  </tr>
  <tr>
    <td>2.1.0</td><td>Debian 12</td><td>s390x</td>
    <td><a href="$base/v2.1.0/TSC-2.1.0-bookworm-s390x.deb">TSC-2.1.0-bookworm-s390x.deb</a></td>
    <td>&nbsp;</td>
  </tr>
  <tr>
    <td>2.1.0</td><td>Windows</td><td>64-bit x86</td>
    <td><a href="$base/v2.1.0/TSC-2.1.0-win64.exe">TSC-2.1.0-win64.exe</a></td>
    <td>MD5 sum:<br/><code>keepme</code></td>
  </tr>
</table>
</body></html>
EOF

cp "$site/index.html" "$work/keep-original.html"
german_site="$work/website/de/download"
mkdir -p "$german_site"
cp "$work/keep-original.html" "$german_site/index.html"


out="$work/run.log"
GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" \
  python3 "$script" "$work/website" --upload > "$out" 2>&1
rc=$?
page="$(cat "$site/index.html")"

[ "$rc" = 0 ] && ok "it runs" || { fail "it exited $rc"; sed 's/^/      /' "$out"; }
if grep -qF "$PUB_SHA" "$german_site/index.html" && grep -qF "$EXPECT_SHA" "$german_site/index.html"; then
    ok "the German page gets both published and computed checksums"
else
    fail "checksums are missing on the German page"
fi


case "$page" in
  *"$PUB_SHA"*) ok "a published checksum is used as it is (the beta2 AppImage case)" ;;
  *) fail "the published SHA256 did not reach the page" ;;
esac
case "$page" in
  *"$PUB_MD5"*) ok "and its MD5 beside it" ;;
  *) fail "the published MD5 did not reach the page" ;;
esac
case "$page" in
  *"$EXPECT_SHA"*) ok "a release with NO checksum file gets one computed from the file" ;;
  *) fail "the computed SHA256 did not reach the page" ;;
esac
case "$page" in
  *"$EXPECT_MD5"*) ok "and its MD5 too" ;;
  *) fail "the computed MD5 did not reach the page" ;;
esac
case "$page" in
  *"$LEGACY_SHA"*) ok "a legacy <stem>.sha256sum is matched by what is INSIDE it" ;;
  *) fail "the legacy-named checksum was not matched to its .deb" ;;
esac
case "$page" in
  *keepme*) ok "a row that already had a checksum is left exactly as it was" ;;
  *) fail "an existing checksum was overwritten" ;;
esac
# The row whose file is not on the release: named in the log, and REMOVED - a page
# that offers a file nobody can download is a broken promise, and it can have no
# checksum either.
if grep -q "bookworm-s390x" "$out"; then
    ok "a link to a file the release does not have is named in the log"
else
    fail "the missing asset was not reported"
fi
case "$page" in
  *TSC-2.1.0-bookworm-s390x.deb*) fail "the row for the missing file is still there" ;;
  *) ok "and its row is gone, so the page offers only what exists" ;;
esac
# ...but the rest of the table is untouched: the row above it and the one below it
# must both survive, or the removal took more than it should.
case "$page" in
  *TSC-2.1.0-bullseye-arm64.deb*) ok "the row before it is untouched" ;;
  *) fail "removing the row took its neighbour with it" ;;
esac
case "$page" in
  *TSC-2.1.0-win64.exe*) ok "and the row after it" ;;
  *) fail "removing the row took the following one with it" ;;
esac
# The edit should be invisible except for the row that went: the next row keeps
# the indentation it had, rather than inheriting the removed row's as well.
if printf '%s' "$page" | grep -qE '^\s{4,}<tr>'; then
    fail "a row was left with the removed row's indentation on top of its own"
else
    ok "and the rows after it keep their own indentation"
fi
# --keep-missing is the way to look without changing anything.
keepdir="$work/keepmissing"
mkdir -p "$keepdir/en/download"
cp "$work/keep-original.html" "$keepdir/en/download/index.html"
GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" \
  python3 "$script" "$keepdir" --keep-missing > "$work/keep.log" 2>&1
if grep -q "bookworm-s390x" "$keepdir/en/download/index.html"; then
    ok "--keep-missing leaves the row alone and only reports it"
else
    fail "--keep-missing removed the row anyway"
fi
# The computed digests are published, so the next run needs no download.
if [ -f "$rel/TSC-2.1.0-bookworm-amd64.deb.sha256sum" ]; then
    ok "--upload publishes the computed checksums back to the release"
else
    fail "--upload did not publish the computed checksums"
fi

# A second run must be a no-op: every cell is filled now.
before="$(md5sum "$site/index.html" | cut -d' ' -f1)"
GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" \
  python3 "$script" "$work/website" >/dev/null 2>&1
after="$(md5sum "$site/index.html" | cut -d' ' -f1)"
[ "$before" = "$after" ] && ok "running it again changes nothing" \
                         || fail "a second run rewrote the page"

# ── dry run changes nothing ──────────────────────────────────────────────────
cp "$site/index.html" "$work/keep.html"
printf '<tr><td>x</td><td><a href="%s/v2.1.0/TSC-2.1.0-bullseye-arm64.deb">f</a></td><td>&nbsp;</td></tr>\n' "$base" >> "$site/index.html"
sum_before="$(md5sum "$site/index.html" | cut -d' ' -f1)"
GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" \
  python3 "$script" "$work/website" --dry-run >/dev/null 2>&1
[ "$(md5sum "$site/index.html" | cut -d' ' -f1)" = "$sum_before" ] \
  && ok "--dry-run reports without writing" || fail "--dry-run wrote to the page"
cp "$work/keep.html" "$site/index.html"

# A newly published disk image needs a link even when there was no macOS table.
refresh="$root/.github/scripts/update-download-pages.py"
for lang in en fi es de; do
    mkdir -p "$work/new-site/$lang/download"
    {
        for platform in windows mac raspi appimage flatpak data ubuntu debian source; do
            printf '<h2 id="downloads-%s">%s</h2>\n<table>\n' "$platform" "$platform"
            printf '<!-- TSC-DOWNLOADS:%s:START -->\n' "$platform"
            if [ "$platform" = windows ]; then
                printf '  <tr><td>2.1.0</td><td><a href="%s/v2.1.0/TSC-2.1.0-win64.exe">Old</a></td><td>&nbsp;</td></tr>\n' "$base"
            fi
            printf '<!-- TSC-DOWNLOADS:%s:END -->\n</table>\n' "$platform"
        done
        printf '<h2 id="installation">Installation</h2>\n'
    } > "$work/new-site/$lang/download/index.html"
done
new_page="$work/new-site/en/download/index.html"
german_page="$work/new-site/de/download/index.html"
cp "$new_page" "$work/before.html"
touch "$rel/.tags/v2.2.0-beta3"
if GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" python3 "$refresh" v2.2.0-beta3 "$work/new-site" && cmp -s "$work/before.html" "$new_page"; then
    ok "empty releases preserve the download tables"
else
    fail "empty releases erase the download tables"
fi
dmg=TSC-2.2.0-beta3-macos-universal.dmg
printf '%s  %s\n' "$PUB_SHA" "$dmg" > "$rel/$dmg.sha256sum"
printf '%s\n' "$dmg" "$dmg.sha256sum" TSC-2.2.0-beta3-macos26-arm64.dmg > "$rel/.tags/v2.2.0-beta3"
if GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" python3 "$refresh" v2.2.0-beta3 "$work/new-site" &&
   grep -q 'id="downloads-mac"' "$new_page" &&
   grep -qF "/releases/download/v2.2.0-beta3/$dmg" "$new_page" &&
   grep -qF "/releases/download/v2.2.0-beta3/$dmg.sha256sum" "$new_page" &&
   grep -qF "$PUB_SHA" "$new_page"; then
    ok "tag refresh creates a macOS download link and shows its checksum"
else
    fail "tag refresh misses the new macOS download link or checksum"
fi

for lang in en fi es de; do
    page="$work/new-site/$lang/download/index.html"
    if grep -Fq '<td>Universal (arm64 + x86_64)</td>' "$page" &&
       grep -Fq '<td>macOS 26</td>' "$page" &&
       grep -Fq '<td>arm64</td>' "$page"; then
        ok "$lang separates the Mac platform and CPU"
    else
        fail "$lang missing Mac build labels"
    fi
done

if grep -q 'Prüfsummen' "$german_page" &&
   grep -qF "$PUB_SHA" "$german_page"; then
    ok "tag refresh updates the German macOS table with the new checksum"
else
    fail "German macOS table or checksum is missing"
fi

# Refresh several releases in reverse publication order. The platform layout
# stays fixed, and each table retains its newer and older rows.
older=TSC-2.2.0-beta2-win64.exe
newer=TSC-2.2.0-beta3-win64.exe
raspi=TSC-2.2.0-beta3-raspberrypios-aarch64.AppImage
data=TSC-2.2.0-beta3-data-all.deb
ubuntu=TSC-2.2.0-beta3-resolute-amd64.deb
debian=TSC-2.2.0-beta3-forky-amd64.deb
printf '%s\n' "$dmg" "$dmg.sha256sum" "$newer" "$raspi" "$ubuntu" "$debian" "$data" > "$rel/.tags/v2.2.0-beta3"
printf '%s\n' "$older" > "$rel/.tags/v2.2.0-beta2"
if GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" python3 "$refresh" v2.2.0-beta3 "$work/new-site" &&
   GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" python3 "$refresh" v2.2.0-beta2 "$work/new-site" &&
   python3 - "$work/new-site" "$newer" "$older" "$raspi" "$data" "$ubuntu" "$debian" <<'PYTEST'
from pathlib import Path
import re
import sys
root, newer, older, raspi, data, ubuntu, debian = sys.argv[1:]
for lang in ("en", "fi", "es", "de"):
    page = Path(root, lang, "download/index.html").read_text()
    assert re.findall(r'<!-- TSC-DOWNLOADS:([a-z]+):START -->', page) == [
        "windows", "mac", "raspi", "appimage", "flatpak", "data", "ubuntu", "debian", "source"
    ]
    assert page.index(newer) < page.index(older) < page.index("TSC-2.1.0-win64.exe")
    assert page.index("TSC-DOWNLOADS:raspi:START") < page.index(raspi) < page.index("TSC-DOWNLOADS:raspi:END")
    assert page.index("TSC-DOWNLOADS:data:START") < page.index(data) < page.index(ubuntu) < page.index(debian)
    assert page.index("TSC-DOWNLOADS:source:END") < page.index('id="installation"')
PYTEST
then
    ok "out-of-order release updates preserve inventory and platform order in all languages"
else
    fail "a release update removed an older release or changed platform order"
fi

# Redirect package downloads only after the release carries the relevant files.
cat >> "$new_page" <<'HTML'
<pre>deb [trusted=yes] https://secretchronicles.org/apt ./</pre>
<pre>wget https://secretchronicles.org/appimage/TSC-x86_64.AppImage
zsync https://secretchronicles.org/appimage/TSC-x86_64.AppImage.zsync</pre>
HTML
image=TSC-2.2.0-beta3-x86_64.AppImage
printf '%s\n' "$dmg" "$image" "Packages.gz" > "$rel/.tags/v2.2.0-beta3"
if GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" python3 "$refresh" v2.2.0-beta3 "$work/new-site" &&
   grep -qF "deb [trusted=yes] https://secretchronicles.org/apt ./" "$new_page" &&
   grep -qF "wget -O TSC-x86_64.AppImage $base/v2.2.0-beta3/$image" "$new_page" &&
   grep -qF "zsync https://secretchronicles.org/appimage/TSC-x86_64.AppImage.zsync" "$new_page"; then
    ok "AppImage downloads use the release and the apt link waits for both metadata files"
else
    fail "package links point at missing assets or change the stable zsync URL"
fi
printf '%s\n' Release >> "$rel/.tags/v2.2.0-beta3"
if GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" python3 "$refresh" v2.2.0-beta3 "$work/new-site" &&
   grep -qF "deb [trusted=yes] $base/v2.2.0-beta3/ ./" "$new_page"; then
    ok "apt points at the release when both metadata files exist"
else
    fail "published apt metadata does not reach the download page"
fi

old_image=TSC-2.2.0-beta2-x86_64.AppImage
printf '%s\n' "$old_image" Packages.gz Release > "$rel/.tags/v2.2.0-beta2"
if GH_FAKE_RELEASE="$rel" GH_REPO="$REPO" PATH="$work/bin:$PATH" python3 "$refresh" v2.2.0-beta2 "$work/new-site" &&
   grep -qF "deb [trusted=yes] $base/v2.2.0-beta3/ ./" "$new_page" &&
   grep -qF "wget -O TSC-x86_64.AppImage $base/v2.2.0-beta3/$image" "$new_page"; then
    ok "refreshing an older release does not downgrade apt or AppImage installation links"
else
    fail "an older release moved installation links backwards"
fi

# ── the workflows ────────────────────────────────────────────────────────────
wf="$root/.github/workflows/website.yml"
if [ -f "$wf" ]; then
    ok "website.yml exists"
else
    fail "website.yml is missing"
fi
if [ -f "$wf" ]; then
    grep -q "fill-download-checksums.py" "$wf" \
      && ok "and it runs the filler" || fail "website.yml does not run the filler"
    # The website workflow does not build packages or repositories.
    if grep -qE "build-(deb|appimage|flatpak|tsc)\.sh|site/apt" "$wf"; then
        fail "website.yml builds packages or repositories"
    else
        ok "no builds or repository rebuilds"
    fi
    grep -q "workflow_call" "$wf" \
      && ok "it is callable by the release workflows" || fail "website.yml has no workflow_call"
fi
for f in release-all release-all-missing; do
    if grep -q "uses: ./.github/workflows/website.yml" "$root/.github/workflows/$f.yml"; then
        ok "$f.yml calls it, so a new build updates the pages"
    else
        fail "$f.yml does not call website.yml"
    fi
done
if grep -q "fill-download-checksums.py" "$root/.github/workflows/Repos.yml"; then
    ok "Repos.yml fills the holes its own rewrite leaves"
else
    fail "Repos.yml does not run the filler after update-download-pages.py"
fi

echo "===== download pages: $passed passed, $failed failed"
[ "$failed" -eq 0 ]
