# Stock Creator Pro 2 display on a Raspberry Pi 3 or 4

**Experimental bench project.** The firmware and host are implemented. An unverified carrier pinout and power circuit are the remaining hardware blockers. There has been no test on a real Creator Pro 2. Keep the screen unplugged from the printer motherboard under Klipper, including when the bridge is off.

## Which adapter to use

The [conversion guide](https://wiki.evilazrael.de/en/flashforge-creator-pro-2) uses a replacement DSI display. For that route, install KlipperScreen as usual and skip this adapter. For the original screen, use the following arrangement.

| Part | Purpose |
|---|---|
| Pi 3 or 4 with Raspberry Pi OS | Runs Moonraker plus either KlipperScreen or GuppyScreen in its own 480 × 320 X session |
| USB data cable and a dedicated original Raspberry Pi Pico (RP2040) | Transfers changed rectangles and returns touch samples over USB CDC |
| 40-contact breakout and short harness or custom PCB | Connects the isolated carrier to the Pico. Measure contact pitch, face and cable orientation first |
| Appropriate supply, backlight circuit, pull-ups and any needed level translation | Determine these from the actual carrier before connecting power |

The USB link is a new protocol specific to this adapter. The LCD receives 16-bit parallel writes. Touch uses a separate SPI bus. This approach keeps the Pi GPIO header free. At 307,200 bytes per full frame, the Pico's 12 Mbit/s USB full-speed link has a theoretical ceiling below 5 full frames per second even before overhead. The bridge sends only changed bands, so small updates cost much less. Actual performance is unmeasured.

## First bring-up

1. Read the [analysis and continuity worksheet](PROTOCOL.md) and [Pico pin assignments](pico/README.md). Verify every P1 contact you will use on the unpowered assembly. Record the specific revision and cable orientation. A bare 40-pin TFT diagram does not describe P1. Use an independent current-limited supply appropriate for the verified carrier. The bridge does not generate a backlight supply.
2. With the display disconnected, flash [ffcp2.uf2](pico/ffcp2.uf2) onto the **dedicated original Pico** using BOOTSEL. Do not put this on the printer MCU. On the Pi, install the host packages and identify the new USB serial device. Run everything below from the repository root, using the normal printer user. Use a stable by-id path if available. Check the device by unplugging and reconnecting only the Pico. Opening the wrong port can interfere with Klipper.

```bash
sudo apt update
sudo apt install python3-serial python3-numpy python3-xlib xvfb xauth
ls -l /dev/serial/by-id/
read -r -p 'Dedicated Pico serial path: ' PICO
python3 ffcp2/bridge.py "$PICO" ping
```

3. Expect `FFCP2 USB bridge v1`. If the serial port is inaccessible, check the port's group and your group membership. On Raspberry Pi OS this typically means adding your user to `dialout` and logging in again. Power everything off before wiring. Only after verifying pinout, voltages, grounds, direction, reset and backlight should you wire and power the isolated assembly. The next command actively drives the bus and probes it twice.

```bash
python3 ffcp2/bridge.py "$PICO" probe --wiring-verified
```

4. Expect two consistent positive IDs. Stop on an inconclusive ID. For a successful probe, check for red, green, blue, white and black bands and a yellow upper-left marker. Calibrate with a stylus. The last command draws dots on the display and prints coordinates. Press and release all corners, then the center. Verify release events and check for phantom taps before enabling clicks. Press Ctrl+C to end the check.

```bash
python3 ffcp2/bridge.py "$PICO" bars --wiring-verified
python3 ffcp2/bridge.py "$PICO" calibrate --wiring-verified
python3 ffcp2/bridge.py "$PICO" check --wiring-verified
```

For a reversed or color-swapped panel, verify the wiring first. Use the controller's MADCTL register settings in [PROTOCOL.md](PROTOCOL.md) as a starting point. Pass the same `--madctl 0xNN` on bars, calibrate and check, then export `FFCP2_MADCTL=0xNN` before launch. The five-point calibration is stored in `~/.ffcp2-touch.json` and tied to the detected chip and orientation.

## Launch real KlipperScreen or GuppyScreen

Install [KlipperScreen](https://klipperscreen.readthedocs.io/en/latest/Installation/) on the Pi for the complete GTK interface. If the ordinary KlipperScreen service is already running, stop it for this session with `sudo systemctl stop KlipperScreen`. The launcher uses `~/KlipperScreen/screen.py` and `~/.KlipperScreen-env/bin/python`. Override with the `KS_DIR` and `KS_PYTHON` environment variables if needed. For the GuppyScreen version, first [build the fork](../README.md).

Start with view-only mode, then Ctrl+C and run the interactive mode when ready. Keep the printer idle and supervised. The virtual X server is local and private. Use one UI at a time.

```bash
ffcp2/launch.sh "$PICO" ks view --wiring-verified
ffcp2/launch.sh "$PICO" ks run --wiring-verified
```

Replace `ks` with `guppy` for the LVGL fork. The launcher stops its children when either process exits. It leaves printer firmware, Klipper configuration and boot services untouched. To roll back, stop the launcher, power down and remove the bridge. Restart the regular service if you previously stopped it. Leave the printer display socket empty. Keep a physical power cut-off accessible. The touchscreen and its software stop button can lag or become unavailable.

## Tests without a printer

From the repository root on Linux with the above packages and `build-essential` installed, run

```bash
python3 ffcp2/pico/check_protocol.py
python3 ffcp2/test_protocol.py -v
FFCP2_TEST_XVFB=1 xvfb-run -a -s "-screen 0 480x320x24 -nolisten tcp" python3 ffcp2/test_host.py -v
```

The tests exercise the actual Python host, C receiver, GPIO command sequence and touch responses using a simulated panel and a pseudo-terminal. The X11 test checks the pixel format and injects an isolated test click. None of these tests measure real signal timing or verify a cable.
