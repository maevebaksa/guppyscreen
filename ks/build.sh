#!/usr/bin/env bash
# Run in the source root with submodules checked out at their pinned commits.
# Debian/Ubuntu dependencies: build-essential cmake libsdl2-dev git.
# Set GUPPY_FFCP2= (empty) for the standard 800x480 SDL desktop simulator.
set -euo pipefail
unset CROSS_COMPILE
export GUPPY_FFCP2="${GUPPY_FFCP2-1}"
jobs="${JOBS:-3}"
for item in lv_drivers:0001-lv_driver_fb_ioctls spdlog:0002-spdlog_fmt_initializer_list lvgl:0003-lvgl-dpi-text-scale; do
  (
    cd "${item%:*}"
    patchfile="../patches/${item#*:}.patch"
    if ! git apply --reverse --check "$patchfile" 2>/dev/null; then
      git apply --check "$patchfile"
      git apply "$patchfile"
    fi
  )
done
make -j"$jobs" -C wpa_supplicant/wpa_supplicant libwpa_client.a
make -j"$jobs" -C libhv libhv
cmake -B spdlog/build -S spdlog -DSPDLOG_BUILD_EXAMPLE=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build spdlog/build --parallel "$jobs" --target spdlog
rm -rf -- build/obj
# The upstream Makefile defaults to a static SDL link, which requires extra system libraries.
export LDFLAGS='-lm -Llibhv/lib -Lspdlog/build -l:libhv.a -latomic -lpthread -Lwpa_supplicant/wpa_supplicant/ -l:libwpa_client.a -lstdc++fs -l:libspdlog.a'
make -j"$jobs"
mkdir -p build/bin/themes build/bin/thumbnails
if [[ ! -e build/bin/guppyconfig.json ]]; then cp ks/guppyconfig.json build/bin/; fi
cp themes/*.json build/bin/themes/
printf '%s\n' 'Built build/bin/guppyscreen. Review build/bin/guppyconfig.json before starting.'
