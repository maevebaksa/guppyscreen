#!/bin/sh
# Installed alongside the Ender binary. Never fall back to the vendor updater.
set -eu
d=/usr/data/guppyscreen
[ -x "$d/maeve-checksum" ] && [ -s "$d/install-ender3v3.sh" ] || {
    echo "Install the Ender SSH bundle first." >&2
    exit 1
}
# Run from a private copy; the update replaces this file and restarts its caller.
trap '' HUP
(
    trap '' HUP
    umask 077
    work=$(mktemp -d "$d/.update.XXXXXX")
    trap 'rm -rf "$work"' EXIT
    cp "$d/install-ender3v3.sh" "$work/install"
    echo "Checking for updates..." > "$d/update.status"
    if sh "$work/install" install > "$d/update.log" 2>&1; then
        if grep -q 'Already current' "$d/update.log"; then
            echo "Already up to date" > "$d/update.status"
        else
            echo "Update installed" > "$d/update.status"
        fi
    else
        echo "Update stopped. See update.log" > "$d/update.status"
    fi
) </dev/null >/dev/null 2>&1 &
