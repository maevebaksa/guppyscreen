#!/bin/sh
# Test the actual installer on a disposable fake printer with a real MIPS archive.
set -eu
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
export root
export MOCK_PID=$$
mkdir -p "$root/bin" "$root/guppyscreen/themes"
cp "$1" "$root/package"
hash=$(sha256sum "$root/package" | cut -d' ' -f1)
export PATH="$root/bin:$PATH"
cat > "$root/bin/wget" <<'EOF'
#!/bin/sh
case "$*" in
  *127.0.0.1*) printf '{"result":{"status":{"print_stats":{"state":"%s"},"idle_timeout":{"state":"Idle"}}}}' "${state:-standby}";;
  *raw.githubusercontent.com/maevebaksa/guppyscreen/*) cp "$root/package" "$2";;
  *) exit 1;;
esac
EOF
cat > "$root/bin/service" <<'EOF'
#!/bin/sh
case "$1" in
  start) touch "$root/running";;
  stop) rm -f "$root/running";;
esac
EOF
printf '#!/bin/sh\n[ -f "$root/running" ] && echo "$MOCK_PID"\n' > "$root/bin/pidof"
printf '#!/bin/sh\nexit 0\n' > "$root/bin/sleep"
chmod +x "$root"/bin/*
sed -e "s|/usr/data|$root|g" -e "s|/etc/init.d/S99guppyscreen|$root/bin/service|" \
    -e 's/^arch=.*/arch=mips/' -e 's/^size=.*/size=480,1600/' install-ender3v3.sh > "$root/test"
d="$root/guppyscreen"
echo original > "$d/guppyscreen"
chmod +x "$d/guppyscreen"
echo upstream > "$d/update.sh"
echo '{"default_printer":"Test"}' > "$d/guppyconfig.json"
touch "$root/running"
if state=printing sh "$root/test" install "$hash"; then exit 1; fi
if sh "$root/test" install "$(printf '%064d' 0)"; then exit 1; fi
grep -qx original "$d/guppyscreen"
sh "$root/test" install "$hash"
grep -q maeve-checksum "$d/update.sh"
jq -e '.default_printer=="Test" and .theme=="klipperscreen"' "$d/guppyconfig.json"
test -x "$d/maeve-checksum"
printf '#!/bin/sh\necho %s\n' "$hash" > "$d/maeve-checksum"
sh "$root/test" install > "$root/repeat"
grep -q 'Already current' "$root/repeat"
sh "$root/test" rollback
grep -qx upstream "$d/update.sh"
grep -qx original "$d/guppyscreen"
test ! -e "$d/maeve-checksum"
echo "Ender install, busy refusal, hash refusal, repeat and rollback passed."
