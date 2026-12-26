#!/bin/bash
# Exercise package selection without installing packages or contacting a release.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:-.}/tsc-packages.XXXXXX")"
scratch="$(cd "$scratch" && pwd)"
trap 'rm -rf "$scratch"' EXIT
cd "$scratch"

# The archived database must be installed with its matching detached signature.
win="$root/.github/scripts/install-win32-dependencies.sh"
grep -qF 'download mingw32.db.sig ' "$win"
grep -qF 'install -m 644 mingw32.db mingw32.db.sig /var/lib/pacman/sync/' "$win"
if grep -qF 'rm -f /var/lib/pacman/sync/mingw32.db.sig' "$win"; then exit 1; fi

grep -qF -- '-e TSC_ARCH_ONLY=1' "$root/.github/workflows/Deb.yml"
grep -qF -- '-e TSC_DATA_ONLY=1' "$root/.github/workflows/Deb.yml"
mkdir -p .github/scripts stage/usr/share/tsc stage/usr/bin bin
cp "$root/.github/scripts/build-deb.sh" .github/scripts/
touch CHANGELOG stage/usr/share/tsc/level stage/usr/bin/tsc
export PATH="$scratch/bin:$PATH" TSC_VERSION=1 TSC_DISTRO=forky TSC_ARCH=amd64
# Keep git configuration isolated and inspect the actual package trees.
cat > bin/git <<'SH'
#!/bin/bash
if [[ "$1" == -C ]]; then echo abc123; fi
SH
cat > bin/dpkg-deb <<'SH'
#!/bin/bash
set -eu
case "$4" in
    *-data-all.deb) test -f "$3/usr/share/tsc/level" && test ! -f "$3/usr/bin/tsc" || exit 1 ;;
    *-forky-amd64.deb) test -f "$3/usr/bin/tsc" && test ! -d "$3/usr/share/tsc" || exit 1
        grep -qF 'Depends: tsc-data (= 1)' "$3/DEBIAN/control" ;;
    *) exit 1 ;;
esac
cp "$3/DEBIAN/control" "$4"
SH
chmod +x bin/*
build() {
    TSC_OUT="$scratch/$1" TSC_ARCH_ONLY="$2" TSC_DATA_ONLY="$3" bash .github/scripts/build-deb.sh
}
build arch 1 0
build data 0 1
build both 0 0
if build conflict 1 1; then exit 1; fi
for suffix in '' .md5sum .sha256sum; do
    binary="TSC-1-forky-amd64.deb$suffix"
    shared="TSC-1-data-all.deb$suffix"
    test -s "arch/$binary" && test ! -e "arch/$shared" || exit 1
    test -s "data/$shared" && test ! -e "data/$binary" || exit 1
    test -s "both/$binary" && test -s "both/$shared" || exit 1
done

# Exercise the release build script in a disposable tree. Simulate the
# intermittent riscv64 CMake crash, permanent failure and unrelated errors.
(
    cp "$root/.github/scripts/build-tsc.sh" .github/scripts/
    mkdir -p tsc/testing
    touch tsc/testing/run-tests.sh
    export TSC_JOBS=1 TSC_STAGE="$scratch/mock-stage"
    cat > bin/cmake <<'SH'
#!/bin/bash
echo "$*" >> ../../configure.log
if (( $(wc -l < ../../configure.log) <= FAIL_COUNT )); then exit "$FAIL_STATUS"; fi
SH
    cat > bin/make <<'SH'
#!/bin/bash
echo "$*" >> ../../make.log
SH
    chmod +x bin/cmake bin/make
    check_configure() {
        local status=0
        : > configure.log
        : > make.log
        TSC_DISTRO="$1" TSC_ARCH="$2" FAIL_STATUS="$3" FAIL_COUNT="$4" \
            bash .github/scripts/build-tsc.sh || status=$?
        [[ $status == "$5" && $(wc -l < configure.log) -eq "$6" ]]
        [[ $(head -1 configure.log) == '-DCMAKE_BUILD_TYPE=Release -DTSC_RELEASE_VERSION=1 -DCMAKE_INSTALL_PREFIX=/usr ..' ]]
        if (( $6 > 1 )); then
            [[ $(grep -c -- ' --fresh \.\.$' configure.log) -eq $(($6 - 1)) ]]
        fi
        if (( status )); then test ! -s make.log; else test -s make.log; fi
    }
    check_configure resolute riscv64 132 2 0 3
    check_configure resolute riscv64 132 5 132 4
    check_configure resolute riscv64 1 1 1 1
    check_configure resolute amd64 132 1 132 1
    check_configure forky riscv64 132 1 132 1
)

# Resolve YAML aliases too, so the retry must use the same build and signing steps.
ruby -ryaml - "$root/.github/workflows" <<'RUBY'
def jobs(file)
  YAML.safe_load(File.read(File.join(ARGV.first, file)), aliases: true).fetch('jobs')
end
mac = jobs('Mac.yml')
recovery = jobs('release-all-missing.yml')
%w[arm intel mac26].each do |id|
  job = mac.fetch(id)
  env = job.fetch('env')
  selector = env.fetch('EXPECTED_OS') + '-' + env.fetch('EXPECTED_ARCH')
  abort selector unless job.fetch('if').include?("contains(fromJSON(needs.version.outputs.only), '#{selector}')")
  abort selector unless job['steps'] == mac['arm']['steps']
end
abort 'universal waits on unrelated jobs' unless mac['universal']['needs'] == %w[version arm intel]
# Every release package goes directly from its producing job to the release.
{
  'AppImage' => %w[build], 'Windows' => %w[build combined],
  'Flatpak' => %w[build], 'Deb' => %w[resolute forky data],
  'Mac' => %w[arm intel mac26 retry26 universal]
}.each do |platform, producers|
  flow = jobs(platform + '.yml')
  prepare = flow.fetch('version').fetch('steps').find { |step| step['id'] == 'release' }
  abort platform unless prepare.fetch('if').include?("github.event_name != 'schedule' && inputs.publish == true")
  abort platform unless prepare.fetch('run').include?('ensure-release.sh')
  producers.each do |id|
    job = flow.fetch(id)
    unless %w[combined retry26 universal].include?(id)
      abort id unless job['needs'] == 'version'
    end
    abort id unless job.fetch('concurrency').include?('needs.version.outputs.release_tag')
    steps = job.fetch('steps')
    upload = steps.index { |step| step['id'] == 'release_upload' }
    artifact = steps.index { |step| step['uses'] == 'actions/upload-artifact@v4' }
    abort id unless upload && artifact && upload < artifact
    abort id unless steps[upload].fetch('if').include?("needs.version.outputs.release_tag != ''")
    abort id unless steps[upload].fetch('run').include?('upload-release-packages.sh')
  end
end
deb = jobs('Deb.yml')
%w[resolute forky].each do |distro|
  abort distro unless deb.fetch(distro + '_scripts')['needs'] == ['version', distro]
end
[[mac, 'mac26', 'retry26'], [recovery, 'universal', 'retry_universal']].each do |flow, id, retry_id|
  attempt = flow.fetch(retry_id)
  abort retry_id unless attempt.fetch('if').include?("!cancelled() && needs.#{id}.result == 'cancelled'")
  abort retry_id unless attempt.fetch('needs').include?(id)
  %w[env steps].each { |key| abort retry_id unless attempt.fetch(key) == flow.fetch(id).fetch(key) }
end
abort 'same recovery queue' unless recovery['universal']['runs-on'].include?("'macos-15-intel'") &&
                                   recovery['retry_universal']['runs-on'].include?("'macos-15'")
abort 'recovery repositories' unless recovery['repos']['needs'] == %w[plan deb appimage flatpak]
abort 'release repositories' unless jobs('release-all.yml')['repos']['needs'] == %w[release deb appimage flatpak]
%w[website done].each do |id|
  abort id unless recovery[id]['needs'].include?('retry_universal')
end
RUBY

# Run the macOS host-tool selection without invoking Homebrew or packaging.
# A usable Ruby avoids a source build on Intel. A missing Rake needs the fallback.
sed -n '/^    tools=(cmake /,/^    tool_brew_bin=/p' "$root/scripts/build-mac.sh" > choose-tools.sh
cat > bin/ruby <<'SH'
#!/bin/bash
[[ "$1" == -rrubygems && "$2" == -e && "$3" == *"Gem.bin_path('rake', 'rake')"* ]] || exit 64
exit "$RAKE_STATUS"
SH
chmod +x bin/ruby
brew_bin=unused
export RAKE_STATUS=0
source ./choose-tools.sh
[[ "$ruby_exe" == "$scratch/bin/ruby" && " ${tools[*]} " != *" ruby "* ]]
export RAKE_STATUS=1
source ./choose-tools.sh
[[ -z "$ruby_exe" && " ${tools[*]} " == *" ruby "* ]]

# Only Python on the hosted Intel runner may overwrite existing links.
sed -n '/^    if (( \${#missing\[@\]} )); then/,/^    fi$/p' "$root/scripts/build-mac.sh" > install-tools.sh
cat > bin/brew <<'SH'
#!/bin/bash
case "$1" in
    --prefix) echo "$PWD/prefix"; exit ;;
    --cache) echo "$PWD/cache"; exit ;;
esac
echo "$*" >> brew.log
if [[ -f failure ]]; then
    cat failure >&2
    mv failure previous
    exit 1
fi
SH
chmod +x bin/brew
repo_dir="$root"
log_dir="$scratch"
brew_bin="$scratch/bin/brew"
missing=(libxml++@2 gettext)
check_install() {
    : > brew.log
    arch_target="$1" RUNNER_ENVIRONMENT="$2" source ./install-tools.sh
    diff -u expected.log brew.log
}
echo 'install --formula libxml++@2 gettext' > expected.log
check_install x86_64 ''
check_install x86_64 self-hosted
check_install arm64 github-hosted
printf '%s\n' 'install --formula --overwrite python' 'install --formula libxml++@2 gettext' > expected.log
check_install x86_64 github-hosted

test -d prefix/var/homebrew/locks
cat > bin/curl <<'SH'
#!/bin/bash
[[ "$*" == *"https://mirrors.kernel.org/gnu/readline/readline83-006 -o "* ]] || exit 1
echo patch > "${!#}"
SH
chmod +x bin/curl
url=https://ftp.gnu.org/gnu/readline/readline83-006
echo "Download failed: $url" > failure
: > brew.log
install_intel_formulae --overwrite python
digest="$(printf %s "$url" | shasum -a 256 | cut -d' ' -f1)"
grep -qx patch "cache/downloads/$digest--readline83-006"
[[ "$(grep -cx 'install --formula --overwrite python' brew.log)" == 2 ]]
echo 'Errno::EEXIST: File exists @ dir_s_mkdir - /usr/local/var/homebrew/locks' > failure
install_intel_formulae gettext
echo 'unrelated build failure' > failure
if install_intel_formulae gettext; then exit 1; fi

# macOS 15 can offer image creation without the --volumeName option.
mkdir -p image/TSC.app/Contents
cat > bin/diskutil <<'SH'
#!/bin/bash
[[ "$*" == 'image create from --help' ]] || exit 64
echo 'Usage: image create from --format'
SH
cat > bin/hdiutil <<'SH'
#!/bin/bash
set -eu
if [[ "$1" == verify ]]; then test -s "$2"; exit; fi
[[ "$*" == "create -volname TSC test -srcfolder image -format UDZO ./test.dmg" ]]
echo fixture > ./test.dmg
SH
printf '#!/bin/bash\nexit 0\n' > bin/codesign
printf '#!/bin/bash\nmd5sum "$2" | cut -d" " -f1\n' > bin/md5
chmod +x bin/*
TSC_MAC_SIGN_IDENTITY=- bash "$root/.github/scripts/make-macos-dmg.sh" image/TSC.app ./test.dmg 'TSC test'
md5sum -c test.dmg.md5sum
sha256sum -c test.dmg.sha256sum

# Exercise architecture selection without changing the host developer tools.
sed -n '/^arch_target=/,/^if \[\[ "\$arch_target" == both \]\]; then$/p' "$root/scripts/build-mac.sh" |
    sed '$d; s|/usr/bin/arch |mock_arch |g; s|/usr/bin/sudo |mock_sudo |g' > choose-arch.sh
mock_arch() {
    [[ "$2" == /usr/bin/true ]] && return 0
    [[ "$*" == "-x86_64 /usr/bin/xcrun --find clang++" &&
       "$DEVELOPER_DIR" == /Applications/Xcode.app/Contents/Developer && "$available" == yes ]]
}
mock_sudo() {
    [[ "$*" == "/usr/bin/xcode-select --switch /Applications/Xcode.app/Contents/Developer" ]] || return 1
    switched=yes
}
intel_brew_compiler() { [[ "$working" == yes || "$switched" == yes ]]; }
check_arch() {
    local host_arch=arm64 apple_silicon=1 TSC_MAC_ARCH="$1" arch_target
    local available="$3" working="$4" switched=no GITHUB_ACTIONS="${6:-}" DEVELOPER_DIR=
    source ./choose-arch.sh
    [[ "$arch_target" == "$2" && "$switched" == "$5" ]]
}
check_arch arm64 arm64 no no no
check_arch both both no no no
check_arch amd64 x86_64 yes no yes
check_arch both both yes yes no
check_arch both both yes no yes
check_arch both both yes no yes
check_arch arm64 arm64 yes no no
check_arch x86_64 x86_64 yes no no true
