#!/bin/sh
# Upgrade an existing full-size Creality GuppyScreen installation in place.
set -eu
umask 077
mode=${1:-install}
case "$mode" in install|check|rollback) ;; *) echo "Usage: sh $0 [install|check|rollback]" >&2; exit 2;; esac
url=https://raw.githubusercontent.com/maevebaksa/guppyscreen/ender-build
d=/usr/data/guppyscreen
svc=/etc/init.d/S99guppyscreen
base=/usr/data/maeve-guppy-backups
fail() { echo "Stopped: $*" >&2; exit 1; }
extras="update.sh install-ender3v3.sh maeve-checksum .version"
stage=
armed=0
locked=0
copy_into() {
    cp -p "$1" "$2.maeve-new" && mv -f "$2.maeve-new" "$2"
}
restore() {
    copy_into "$1/guppyscreen" "$d/guppyscreen" &&
    copy_into "$1/guppyconfig.json" "$d/guppyconfig.json" || return 1
    for file in $extras; do
        if [ -f "$1/$file" ]; then
            copy_into "$1/$file" "$d/$file" || return 1
        else
            rm -f "$d/$file" || return 1
        fi
    done
    if [ -f "$1/klipperscreen.json" ]; then
        copy_into "$1/klipperscreen.json" "$d/themes/klipperscreen.json"
    else
        rm -f "$d/themes/klipperscreen.json"
    fi
}
cleanup() {
    result=$?
    trap - EXIT HUP INT TERM
    set +e
    if [ "$armed" = 1 ]; then
        echo "Startup failed or interrupted. Restoring $backup"
        "$svc" stop
        sleep 2
        restore "$backup" && "$svc" start || echo "Recovery failed. Check $backup via SSH."
        result=1
    fi
    if [ -n "$stage" ]; then rm -rf "$stage"; fi
    if [ "$locked" = 1 ]; then rmdir "$base/.lock"; fi
    exit "$result"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
arch=$(uname -m)
size=$(cat /sys/class/graphics/fb0/virtual_size)
echo "CPU $arch | framebuffer $size | service $svc"
case "$arch" in mips|mipsel) ;; *) fail "Expected a MIPS printer";; esac
case "$size" in 480,800|480,1600|480,2400) ;; *) fail "Unexpected display size for the rotated build";; esac
[ -x "$svc" ] && [ -x "$d/guppyscreen" ] && [ -s "$d/guppyconfig.json" ] || fail "Standard GuppyScreen installation not found"
[ ! -L "$d/guppyscreen" ] && [ ! -L "$d/guppyconfig.json" ] || fail "Custom symlinks detected"
for cmd in jq wget pidof mktemp tar dd od sha256sum; do
    command -v "$cmd" >/dev/null || fail "$cmd is required"
done
idle() {
    state=$(wget -q -O - 'http://127.0.0.1:7125/printer/objects/query?print_stats&idle_timeout' | jq -r '.result.status | [.print_stats.state,.idle_timeout.state] | join("/")')
    echo "Moonraker print/idle state: $state"
    case "$state" in standby/Idle|complete/Idle|cancelled/Idle|standby/Ready|complete/Ready|cancelled/Ready) ;; *) fail "Printer busy, paused or unavailable";; esac
}
idle
if [ "$mode" != rollback ]; then
    jq -e 'type=="object"' "$d/guppyconfig.json" >/dev/null || fail "Invalid config"
fi
if [ "$mode" = check ]; then echo "Preflight passed. No changes made."; exit 0; fi
mkdir -p "$base"
mkdir "$base/.lock" || fail "Install lock exists at $base/.lock"
locked=1
stage=$(mktemp -d "$base/stage.XXXXXX")
if [ "$mode" = install ]; then
    pkg="$stage/nightly.tar.gz"
    echo "Fetching Maeve's full-size MIPS build..."
    expected=${2:-}
    if [ -z "$expected" ]; then
        [ -x "$d/maeve-checksum" ] || fail "First install needs the pinned SHA-256 from the Ender bundle."
        expected=$("$d/maeve-checksum") || fail "Could not verify the fork manifest. Check network and printer clock."
    fi
    case "$expected" in *[!0-9a-f]*|'') fail "Invalid SHA-256";; esac
    [ "${#expected}" -eq 64 ] || fail "Invalid SHA-256 length"
    if [ -n "${3:-}" ]; then
        case "$3" in *[!a-f0-9]*) fail "Invalid bundle revision";; esac
        url="https://raw.githubusercontent.com/maevebaksa/guppyscreen/$3"
    fi
    wget -O "$pkg" "$url/guppyscreen.tar.gz" || fail "Ender build unavailable"
    actual=$(sha256sum "$pkg")
    [ "${actual%% *}" = "$expected" ] || fail "Archive checksum mismatch. Existing installation untouched."
    # Extract only the executable, theme and metadata. Never run bundled installers.
    mkdir -p "$stage/guppyscreen/themes"
    for part in guppyscreen themes/klipperscreen.json $extras; do
        tar -xzOf "$pkg" "./guppyscreen/$part" > "$stage/guppyscreen/$part"
        [ -s "$stage/guppyscreen/$part" ] || fail "Missing $part in fork release"
    done
    src="$stage/guppyscreen"
    jq -e '.asset_name=="guppyscreen.tar.gz"' "$src/.version" >/dev/null || fail "Wrong build"
    header=$(dd if="$src/guppyscreen" bs=20 count=1 2>/dev/null | od -An -tx1 | tr -d ' \n')
    case "$header" in 7f454c460101*0800) ;; *) fail "Expected a 32-bit MIPS little-endian executable";; esac
    jq -e 'type=="object"' "$src/themes/klipperscreen.json" >/dev/null || fail "Invalid theme"
    cat "$src/.version"
    jq '.theme="klipperscreen"' "$d/guppyconfig.json" > "$src/guppyconfig.json"
    cp "$src/themes/klipperscreen.json" "$src/klipperscreen.json"
    chmod 755 "$src/guppyscreen" "$src/update.sh" "$src/install-ender3v3.sh" "$src/maeve-checksum"
    if [ -f "$d/.version" ] && [ "$(jq -r '.maeve_bundle // empty' "$d/.version" 2>/dev/null || true)" = "$expected" ] && [ -x "$d/maeve-checksum" ]; then
        echo "Already current"
        exit 0
    fi
    jq --arg hash "$expected" '.maeve_bundle=$hash' "$src/.version" > "$src/meta"
    mv "$src/meta" "$src/.version"
else
    [ -s "$base/latest" ] || fail "No previous installation saved"
    name=$(cat "$base/latest")
    case "$name" in ''|*[!0-9-]*) fail "Invalid backup reference";; esac
    src="$base/$name"
fi
[ -x "$src/guppyscreen" ] && [ -s "$src/guppyconfig.json" ] || fail "Incomplete package or backup"
backup="$base/$(date +%Y%m%d-%H%M%S)-$$"
mkdir "$backup"
cp -p "$d/guppyscreen" "$d/guppyconfig.json" "$backup/"
if [ -f "$d/themes/klipperscreen.json" ]; then cp -p "$d/themes/klipperscreen.json" "$backup/"; fi
for file in $extras; do
    if [ -f "$d/$file" ]; then cp -p "$d/$file" "$backup/"; fi
done
echo "Backup: $backup"
mkdir -p "$d/themes"
idle
if [ "$mode" = install ]; then
    basename "$backup" > "$base/latest.new"
    mv "$base/latest.new" "$base/latest"
fi
armed=1
"$svc" stop
sleep 3
if pidof guppyscreen >/dev/null; then fail "Old process still running"; fi
restore "$src"
"$svc" start
sleep 5
pid=$(pidof guppyscreen) || fail "No GuppyScreen process"
sleep 10
[ "$pid" = "$(pidof guppyscreen)" ] && kill -0 "$pid" || fail "GuppyScreen restarted or exited"
armed=0
echo "GuppyScreen $mode finished. Check display, touch and temperatures."
