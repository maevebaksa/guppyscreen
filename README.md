# GuppyScreen with KlipperScreen styling

A fork of [ballaswag/guppyscreen](https://github.com/ballaswag/guppyscreen) for a landscape touchscreen. It uses GuppyScreen's C++/LVGL client and Moonraker connection. The dashboard follows the default KlipperScreen Z-Bolt design. The experimental [Creator Pro 2 adapter](ffcp2/README.md) also runs **the original GTK KlipperScreen** when you want all of its panels and behavior.

![480 × 320 GuppyScreen dashboard with dual tools and bed](ks/home.png)

The screenshot is the compiled client connected to simulated Moonraker data. The menu follows Move, Temperature, Extrude, More and Print. Tap a heater to set its target. The rail provides Back, Main, Macros and emergency stop. More opens fans, LEDs, macros, console, tuning and settings. The temperature graph requests Moonraker history at startup and keeps five minutes of one-second samples. The active tool reading follows the toolhead in the extrusion panel.

![Additional printer controls](ks/more.png)

## Pick the hardware path

- **Stock FlashForge Creator Pro 2 display** — read the [protocol investigation and continuity worksheet](ffcp2/PROTOCOL.md) and [USB bridge instructions](ffcp2/README.md) first. The [Pico firmware](ffcp2/pico/ffcp2.uf2) is for a separate RP2040 board. The carrier ribbon assignment, power and backlight circuit still need physical verification. Do not connect the stock display to Pi DSI or leave it connected to the printer running Klipper.
- **Replacement DSI screen like the guide** — use regular KlipperScreen on the Pi, or run the SDL build below in a local graphical session. No Pico is needed.
- **Existing Linux touch display** — use the SDL client in an X session or adapt GuppyScreen's existing framebuffer targets. Only the Linux SDL build has been exercised for this fork.

## Ender-3 V3 with existing GuppyScreen

Use the full-size MIPS archive on [ender-build](https://github.com/maevebaksa/guppyscreen/tree/ender-build). The first installation requires the SHA-256 of both install-ender3v3.sh and guppyscreen.tar.gz from the successful Publish Ender SSH bundle job, plus its published revision. Verify the downloaded installer against that trusted hash before running `sh /tmp/guppy.sh install ARCHIVE_SHA256 BUNDLE_REVISION`. The regular release archive alone lacks the Ender TLS helper.

[View the latest 800 × 480 simulator screenshots](https://github.com/maevebaksa/guppyscreen/tree/ender-previews).

Then choose **More → Settings → Update UI** on an idle printer. The updater authenticates the fork checksum using an embedded CA bundle and verifies the download before stopping GuppyScreen. The clock must be correct. Status and logs are in /usr/data/guppyscreen/update.status and update.log. Use `sh /usr/data/guppyscreen/install-ender3v3.sh rollback` to restore the previous installation. Upstream helper reinstalls may replace the fork.

Additional panel icons in ks/panels and their 4-bit masks in src/panel_icons.h come from the same KlipperScreen Z-Bolt revision and AGPL license as ks/icons. Masks are resized to 52 and 32 pixels and packed high nibble first.

## Build on Debian or Raspberry Pi OS

These commands build the fork, including the pinned LVGL dependencies. The original installers and updater fetch upstream binaries and will not install this interface. Use a fresh checkout to keep the changes separate from an existing installation.

```bash
sudo apt update
sudo apt install git build-essential cmake libsdl2-dev
git clone --recursive https://github.com/maevebaksa/guppyscreen.git
cd guppyscreen
JOBS=1 ./ks/build.sh
```

The default output is 480 × 320. For an 800 × 480 desktop build use `GUPPY_FFCP2= JOBS=1 ./ks/build.sh`. The script patches the three dependency checkouts using the upstream patches. It rebuilds the object directory, preserves an existing runtime configuration and uses the included [two-tool example](ks/guppyconfig.json) on a fresh installation.

Check `build/bin/guppyconfig.json` before connecting. It defaults to a local Moonraker server on port 7125. Check the names of your heaters and any filament macros. The home screen lets you control individual heaters. Changing tools and parking the carriages depend on your own Klipper configuration. The example does not supply IDEX motion macros. Check available travel and tool selection before using the move or extrusion commands.

For a normal desktop session run the following from the repository root.

```bash
(cd build/bin && ./guppyscreen)
```

For a Pico-connected stock display use [the isolated X session launcher](ffcp2/README.md#launch-real-klipperscreen-or-guppyscreen) instead. To rebuild after a fast-forward update, run `git pull --ff-only` and repeat the build. If a future version changes submodule commits, review local submodule patches before running `git submodule update --init --recursive`.

## What is verified

The fork renders in a Linux SDL simulator. We tested 480 × 320 and 800 × 480 layouts during development. The offline tests cover navigation, changing the second heater target against a mock server, the emergency confirmation and a simulated print. The styling carries into controls, while secondary panel geometry, fonts, dialogues and print workflows still differ from GTK KlipperScreen. For exact visual and functional parity choose the original KlipperScreen through the bridge. The Pi build, physical adapter, panel and printer remain untested.

To reproduce the screenshots on Linux with the default build, install Pillow and websockets 13 or later in a virtual environment. The harness uses an isolated dummy display, a temporary configuration and a local mock server. It makes no printer connection.

```bash
python3 -m venv .venv-test
.venv-test/bin/pip install pillow 'websockets>=13'
.venv-test/bin/python ks/test/run.py home.png
.venv-test/bin/python ks/test/run.py more.png 419,169
.venv-test/bin/python ks/test/run.py status.png --printing
.venv-test/bin/python ks/test/run.py emergency.png 21,277
.venv-test/bin/python ks/test/run.py target.png 415,82 140,120 290,80 321,155 385,212 452,282
```

The last test should log a simulated `SET_HEATER_TEMPERATURE HEATER=extruder1 TARGET=148`. See [the adapter tests](ffcp2/README.md#tests-without-a-printer) for the independent firmware and X11 checks.

## Credits and source

GuppyScreen retains its [GPLv3 license](LICENSE) and [upstream documentation](UPSTREAM.md). The Z-Bolt SVG subset in [ks/icons](ks/icons) comes from [KlipperScreen](https://github.com/KlipperScreen/KlipperScreen/tree/762eadb58ccbc84330b53e70b1a5e8b7b2cc4d9a/styles/z-bolt), with its [AGPLv3 license](ks/icons/LICENSE). The generator converts SVGs into LVGL alpha masks. To regenerate the checked-in header install CairoSVG and Pillow and run `python3 ks/generate_icons.py`. The complete corresponding source is in this repository, including the original vector files. See the [Pico notices](ffcp2/pico/THIRD-PARTY.txt) for SDK components.
