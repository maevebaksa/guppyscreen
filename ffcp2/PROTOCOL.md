# Creator Pro 2 stock screen protocol

FlashForge's Creator Pro 2 firmware contains a **16-bit Intel 8080–style LCD interface** and a **separate SPI resistive touch interface**. The printer MCU writes pixels directly to the LCD. A serial terminal, Raspberry Pi DSI cable or Klipper configuration entry alone cannot drive this assembly.

The 480 × 320 landscape panel takes one RGB565 word per pixel. Both ILI9481 and ILI9488 variants appear in the stock software. Identify the individual unit before selecting a driver. These findings come from firmware and datasheets. This project has no measurements from a physical printer.

## Keep the printer isolated

Follow [Evil Azrael's conversion guide](https://wiki.evilazrael.de/en/flashforge-creator-pro-2) and unplug the display with power removed before flashing. The guide's KlipperScreen installation uses a replacement DSI screen. Its MCU table and component list helped identify the stock assembly. The printer's SPI3 wires also serve the ADS1118 extruder temperature converter. Leave the printer's display socket empty when running the separate bridge. Never drive the ribbon from the adapter and printer at the same time.

## Connector identification and continuity worksheet

The [Bilby3D rear photo of a Creator Pro 2 spare](https://b3d.com.au/imgProd/ptScreenFFcp2_BACK.jpg) shows **two different 40-contact connectors**. Viewed from the component side with the board's two edge cutouts at right, P1 is horizontal on the left with 1 at left and 40 at right. P2 is vertical at right with the raw display tail installed. Verify those markings and your own board revision before using this orientation. The number of contacts alone says nothing about pin compatibility.

The table gives **physical leg numbers on the printer's STM32F407ZG LQFP144**, with a blank column for the *display carrier's P1* contacts. No verified P1 pinout was found. The numbers in the STM32 column must never be used as ribbon positions. Match the package dot and top view in [ST DS8626, LQFP144 and FSMC pin tables](https://www.st.com/resource/en/datasheet/stm32f407zg.pdf#page=45).

| Signal | MCU port | STM32 leg | Function or second check | Measured P1 |
|---|---|---:|---|---|
| DB0 | PD14 | 85 | FSMC D0, least significant | |
| DB1 | PD15 | 86 | FSMC D1 | |
| DB2 | PD0 | 114 | FSMC D2 | |
| DB3 | PD1 | 115 | FSMC D3 | |
| DB4 | PE7 | 58 | FSMC D4 | |
| DB5 | PE8 | 59 | FSMC D5 | |
| DB6 | PE9 | 60 | FSMC D6 | |
| DB7 | PE10 | 63 | FSMC D7 | |
| DB8 | PE11 | 64 | FSMC D8 | |
| DB9 | PE12 | 65 | FSMC D9 | |
| DB10 | PE13 | 66 | FSMC D10 | |
| DB11 | PE14 | 67 | FSMC D11 | |
| DB12 | PE15 | 68 | FSMC D12 | |
| DB13 | PD8 | 77 | FSMC D13 | |
| DB14 | PD9 | 78 | FSMC D14 | |
| DB15 | PD10 | 79 | FSMC D15, most significant | |
| LCD_CS# | PD7 | 123 | NE1, select low | |
| LCD_DC | PD11 | 80 | A16, low for command | |
| LCD_WR# | PD5 | 119 | NWE, rising edge latches | |
| LCD_RD# | PD4 | 118 | NOE, low for read | |
| LCD_RESET# | PD13 | 82 | Reset pulse inferred from both init routines | |
| BL_EN candidate | PG11 | 126 | High after display on, check transistor circuit | |
| T_CS# | PA15 | 110 | XPT2046 TSSOP pin 15 | |
| T_CLK | PC10 | 111 | XPT2046 TSSOP pin 16 | |
| T_DO (MISO) | PC11 | 112 | XPT2046 TSSOP pin 12 | |
| T_DI (MOSI) | PC12 | 113 | XPT2046 TSSOP pin 14 | |
| T_IRQ# candidate | PG10 | 125 | Check XPT2046 TSSOP pin 11 | |
| GND | — | — | Check XPT2046 TSSOP pin 6 and ground plane | |
| Logic supply | — | — | Trace regulators, VCC and IOVDD on actual board | |
| Backlight supply | — | — | Trace switch, resistors, LED returns and supply | |

1. Disconnect mains, USB, programmers and any other supplies. Keep the ribbon unplugged from the display. Identify both ends and map cable orientation separately with an ohmmeter. Account for reversed contact faces and any adapter that changes pin order.
2. With the **unpowered** mainboard, trace each MCU leg to the corresponding socket contact using a fine probe and preferably an FFC breakout. Record the matching P1 contact after accounting for cable orientation. Check resistance as well as continuity. Series resistors can prevent a continuity beep. Verify there is no adjacent short.
3. Separately trace P1 on the loose display carrier. The [XPT2046 package drawing](https://files.waveshare.com/upload/9/98/XPT2046-EN.pdf#page=8) gives independent checks for touch if the chip is TSSOP-16. Check the package and pin-1 mark first. Logic supply, touch I/O supply, LED power and backlight enable may be distinct. Establish regulator direction, polarity, operating voltage and required current for each used rail before powering anything. Never source LED current from a GPIO.
4. Leave unknown pins open. In particular, PD13 is marked uncertain in the guide, yet both firmware initialization routines pulse it. Verify that path and PG11 at the carrier before connecting them. The firmware alone cannot establish the physical net, a buffer's polarity or voltage, or the correct backlight supply.
5. After electrical verification, power only the isolated display and bridge using compatible logic and current-limited supplies. Check the ID twice, then test color bars and corner alignment before enabling touch input. Keep the printer disconnected for these tests.

[Micros lists the INANBO-T35C-V16-A2](https://www.micros.com.pl/en/product/o-tft-3-5tp-ips,92192.html) identified in the guide. Its [linked T35C-ILI9488-V1 module drawing](https://www.micros.com.pl/mediaserver/info-o%20tft-3.5tp-ips.pdf) describes the **bare panel**. Its revision differs and its drawing and table disagree on terminal 40. Treat this only as a possible cross-check at P2. Do not apply its supply ratings or pin numbering to P1.

## Firmware evidence

The source is [FlashForge's Creator Series download page](https://www.flashforge.com/blogs/download-center-1/creator-series), [Creator Pro 2 firmware 1.8](https://en.fss.flashforge.com/10000/software/41cd27c0c286f425cfc495877c0ec496.zip). The inspected file was `creatorp2_v1.8_20210221.bin` with SHA-256 `c6f07092dce5797bae0ce9b650f63f3adf34fe9a0b8eb99ab8a64fddfbe70dfc`. The vendor binary is excluded from this project. Values below are byte offsets from the start of that file, decoded as little-endian ARM Thumb instructions for interoperability. They identify routines present in this release. They do not prove which startup code ran on any particular printer.

| File offset | Observation |
|---|---|
| `0x267BA` | AF12 on GPIOD mask `0xCFB3` and GPIOE mask `0xFF80`, plus GPIO outputs PG11 and PD13. |
| `0x33FEC`, `0x33FF4` | Halfword stores to `0x60000000` for commands and `0x60020000` for data. On a 16-bit FSMC bus this CPU byte address difference selects external A16. |
| `0x26940` | Probe `04` with four reads, followed by `BF` with six. The fourth and fifth reads of `BF` determine the controller branch. |
| `0x269CC`, `0x26BE2` | Two reset and initialization sequences, both using RGB565 and inversion on. Both raise PG11 and include a 153,600-pixel solid red fill. |
| `0x26E14` | Rectangle transfer with inclusive column and row endpoints. |
| `0x0AD3A`, `0x0ABD0`, `0x06D34` | SPI3 AF6 on PC10–12, software selection on PA15 and three-byte ADC reads. |
| `0x0AC16`, `0x0AC9A` | Sort five samples, average the middle three, compare two sets. |
| `0x146E4`, `0x25D70` | Calibration waits for PG10 low before sampling. The first coordinate is reflected for one controller branch. |

## LCD transaction details

Keep CS# low during each transaction. Set DC low for the command byte on DB7…0, then high for each parameter or pixel. Transfer each parameter in a separate 16-bit write with the upper byte zero. Keep RD# high during writes. Before reading, turn all 16 data pins into inputs and keep WR# high. Release RD# and CS# and allow the controller to release the bus before driving again.

| Identification | Landscape setting | Pixel format |
|---|---|---|
| [ILI9481 device code](https://www.displayfuture.com/Display/datasheet/controller/ILI9481.pdf#page=100) at `BF`, reads 4 and 5 give `94 81` | `36 28` | `3A 55` |
| [ILI9488 ID4](https://support.midasdisplays.com/wp-content/uploads/2025/06/ILI9488.pdf#page=146) at `D3`, reads 3 and 4 give `94 88` | `36 68` | `3A 55` |

Read counts start at one and include dummy reads. The stock probe assumes ILI9488 whenever the 9481 check fails. An open bus can therefore look like an ILI9488 to stock software. Require a positive ID on the workbench. All zeros, all ones or changing results warrant a wiring and timing check. The `D3` test is an additional cross-check for the 9488. On a confirmed 9481, avoid issuing `D3`, which has another purpose there.

For a rectangle starting at (x, y) with width w and height h, issue `2A` with x and x+w−1, then `2B` with y and y+h−1. Send each endpoint high byte first. Issue `2C` and write w×h RGB565 words, one pulse per pixel. A full frame starts with `2A 00 00 01 DF`, `2B 00 00 01 3F`, `2C` and carries 307,200 pixel bytes. The display retains the rest of the picture, so only changed regions need to cross USB. The USB packet framing in this project is specific to the new adapter.

## Touch transaction details

The XPT2046 uses active-low chip select, SPI mode 0, MSB first, eight bits per transfer. Hold touch CS# low across one command and two zero bytes. For each channel, recover the 12-bit value with `((rx[1] << 8) | rx[2]) >> 3 & 0xfff`. The printer reads `90` and `D0`. Axis order and direction depend on display orientation and mounting. Calibrate using points on the actual glass. Confirm that lifting the stylus ends the press and all four corners report the expected screen coordinates before connecting any UI to an active printer.
