# Creator Pro 2 USB display adapter

This firmware runs on an **original Raspberry Pi Pico (RP2040)** connected by USB to the Linux host. The Pico drives the isolated stock display and samples the XPT2046. It has no connection to Klipper's MCU and sends no printer commands. The included UF2 cross-compiled with Pico SDK 1.5.1 and Arm GNU 12.2.1. Packet tests use simulated I/O. Physical display, electrical timing, actual refresh rate and touch behavior remain unverified.

## Before connecting the display

1. Power down, unplug the printer and remove USB power before touching the cable. Disconnect the display ribbon from the printer. Keep it disconnected from the printer board throughout the conversion. The original touch SPI bus is also used by the extruder temperature sensors.
2. Identify the carrier revision and pin 1, including which face of the ribbon has exposed contacts. Confirm each contact by continuity on unpowered hardware. **The table below specifies new Pico assignments only.** It does not give ribbon positions. Raw TFT glass pinouts cannot establish the pinout on a carrier fitted with a touch controller.
3. Determine logic voltage, panel supply requirements and backlight drive separately. The Pico uses 3.3 V I/O. Never put 5 V on its signal pins. Use a compatible interface for each direction, including both directions on DB0–15. Check any level translator's direction and output-enable timing before ID reads. Use short connections and a common logic ground. Avoid back-powering either device through signal lines.
4. Verify the carrier keeps CS, RD, WR, RESET and T_CS inactive high while the Pico is starting or disconnected. Add appropriate pull-ups to the verified I/O rail if needed. RESET must be controllable. The panel must already be strapped for 16-bit 8080 mode.
5. Backlight power is external to the firmware. Trace the carrier's driver circuit and identify any enable input before using it. A confirmed logic enable can be held at its specified on level through an appropriate pull resistor. A raw LED string requires a suitable constant-current driver. Never power a backlight from a GPIO. Leave power disconnected until all rails, polarities, contact assignments and current requirements have been established.

## New Pico assignments

“GP” is the board's GPIO label. The physical header numbers below refer only to an original Pico. A slash denotes an active-low signal.

| Display signal | Pico GPIO | Pico header pin | Direction at Pico |
| --- | --- | --- | --- |
| DB0–DB7 in order | GP0–GP7 | 1, 2, 4, 5, 6, 7, 9, 10 | Bidirectional |
| DB8–DB15 in order | GP8–GP15 | 11, 12, 14, 15, 16, 17, 19, 20 | Bidirectional |
| /LCD_CS | GP16 | 21 | Out |
| D/C or RS | GP17 | 22 | Out, low command |
| /WR | GP18 | 24 | Out |
| /RD | GP19 | 25 | Out |
| /LCD_RESET | GP20 | 26 | Out |
| /T_CS | GP22 | 29 | Out |
| T_CLK | GP26 | 31 | Out, SPI1 clock |
| T_DIN | GP27 | 32 | Out, SPI1 MOSI |
| T_DO | GP28 | 34 | In, SPI1 MISO |
| GND | GND | e.g. 23 | Common reference |

Leave GP21 and PENIRQ unconnected. The firmware reads touch pressure instead of relying on PENIRQ. No display supply comes from this assignment.

## Flash and test

Use a dedicated Pico. Flashing replaces its current program. With no panel connected, hold BOOTSEL while connecting the Pico to a computer with a USB data cable. Release BOOTSEL, then copy `ffcp2.uf2` onto the RPI-RP2 drive. The Pico reboots as a USB CDC serial port. Do **not** flash this file onto the printer mainboard.

Verify ping with the Pico alone. Wire only after the checks above. The ID operation actively drives reset and command signals. It reads the low byte of each parallel read and then releases the bus. Repeat and verify stable identification before enabling a profile.

| Controller | ID register | Expected hex bytes, including dummy | Default MADCTL |
| --- | --- | --- | --- |
| ILI9481 | BF | xx 02 04 94 81 FF | 28 |
| ILI9488 | D3 | xx 00 94 88 | 68 |

A flat 00, FF, echoed command or unstable response is inconclusive. Stop and check cable orientation, bus direction, RD, reset and voltage levels. Never choose a chip by elimination alone. The Linux host must select the verified profile. Verify colors, edges and orientation with a test pattern before calibration. With touch connected, check released and pressed values before enabling input. The XPT2046 raw channels may be swapped or inverted relative to screen coordinates. Recalibrate after changing MADCTL.

## Rebuild and check

On Debian with a C compiler, Arm embedded GCC, newlib, CMake, Make, Git and Python 3 installed, run these commands from this directory. The SDK must include its TinyUSB submodule.

```sh
git clone --depth 1 --branch 1.5.1 https://github.com/raspberrypi/pico-sdk.git ../pico-sdk
git -C ../pico-sdk submodule update --init lib/tinyusb
export PICO_SDK_PATH="$(cd ../pico-sdk && pwd)"
cmake -S . -B build -DPICO_BOARD=pico
cmake --build build -j2
python3 check_protocol.py
```

The rebuilt binary is `build/ffcp2.uf2`. See `THIRD-PARTY.txt` for library notices. The native tests compile the same parser as the board firmware. They check fragmented traffic, corrupt or truncated requests, range checks, initialization, both profiles, maximum rectangle size and disconnect.

## USB protocol v1

Open the CDC port in binary mode with DTR high. Nominal baud is 115200. Send one request at a time and wait for each matching response. Allow at least two seconds for a response. After 500 ms without a byte the receiver discards an incomplete request. Closing the port with DTR dropped releases the GPIOs. Explicit release is preferred.

```python
import struct, zlib
def packet(op, seq, payload=b''):
    body = struct.pack('<4sBBH', b'FCP2', op, seq, len(payload)) + payload
    return body + struct.pack('<I', zlib.crc32(body))
```

A reply is one ASCII line ending in LF. It starts with `OK seq` or `ERR seq reason`. Numeric response fields are decimal. The sequence number is an unsigned byte. All multi-byte request values are little-endian.

| Op | Request payload | Success fields after sequence |
| --- | --- | --- |
| 0 | Empty, no GPIO action | FFCP2 1 |
| 1 | Empty, reset and read IDs, invalidate previous init | 04 × 4, BF × 6, D3 × 4 bytes including dummies. The D3 slots are zero-filled on a positive 9481 match |
| 2 | Chip byte 0x81 or 0x88, then MADCTL byte | None, resets display and enables touch |
| 3 | Four uint16 values x, y, width, height, followed by row-major RGB565 pixels | None |
| 4 | Empty | X, Y, Z1, Z2 raw 12-bit values |
| 5 | Empty, high-impedance release | None |

Opcodes 3 and 4 require a successful init. The firmware accepts landscape MADCTL values with bit 5 set and only bits 7, 6 and 3 variable. Rectangles have a 480 × 320 boundary and a 16,384 pixel limit. At full width, send at most 34 rows per request. Smaller strips shorten delays between touch polls. A complete frame is 307,200 bytes, so send changed areas whenever possible.

## Hardware references

- [Conversion guide and carrier identification](https://wiki.evilazrael.de/en/flashforge-creator-pro-2)
- [ILI9481 device code, page 100](https://www.displayfuture.com/Display/datasheet/controller/ILI9481.pdf#page=100)
- [ILI9488 16-bit interface, page 126 and ID4, page 262](https://files.waveshare.com/upload/2/2d/ILI9488_Data_Sheet.pdf#page=126)
- [XPT2046 serial touch controller](https://grobotronics.com/images/datasheets/xpt2046-datasheet.pdf)
- [Raspberry Pi Pico pinout](https://datasheets.raspberrypi.com/pico/Pico-R3-A4-Pinout.pdf)
