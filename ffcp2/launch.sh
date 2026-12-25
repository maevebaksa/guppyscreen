#!/usr/bin/env bash
# Keep XTEST scoped to a dedicated, local virtual display. Start no system services.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
if [[ $# != 4 || $4 != --wiring-verified || ! $2 =~ ^(ks|guppy)$ || ! $3 =~ ^(view|run)$ ]]; then
    echo "Usage: $0 /dev/serial/by-id/... ks|guppy view|run --wiring-verified" >&2
    exit 2
fi
if [[ -z ${FFCP2_SESSION:-} ]]; then
    exec xvfb-run -a -s "-screen 0 480x320x24 -nolisten tcp -noreset -s 0" env FFCP2_SESSION=1 "$here/launch.sh" "$@"
fi
export GDK_BACKEND=x11 SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software
device=$1
mode=$3
madctl=()
if [[ -n ${FFCP2_MADCTL:-} ]]; then madctl=(--madctl "$FFCP2_MADCTL"); fi
if [[ $2 == ks ]]; then
    cd "${KS_DIR:-$HOME/KlipperScreen}"
    ui=("${KS_PYTHON:-$HOME/.KlipperScreen-env/bin/python}" "$PWD/screen.py")
else
    cd "$here/../build/bin"
    test -s guppyconfig.json || { echo 'Missing GuppyScreen configuration' >&2; exit 2; }
    ui=("$PWD/guppyscreen")
fi
[[ -x ${ui[0]} ]] || { echo "Missing ${ui[0]}" >&2; exit 2; }
children=()
cleanup() {
    if (( ${#children[@]} )); then
        kill "${children[@]}" 2>/dev/null || :
        wait || :
    fi
}
trap cleanup EXIT
trap 'exit 130' INT TERM
"${ui[@]}" &
children+=("$!")
/usr/bin/python3 -u "$here/bridge.py" "$device" "$mode" --wiring-verified "${madctl[@]}" &
children+=("$!")
wait -n
