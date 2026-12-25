"""Linux integration check. No USB devices, printer or X server required."""
import os
from pathlib import Path
import pty
import subprocess
import tempfile
import unittest

import numpy as np
import serial

from bridge import Panel, ROTATION

PICO = Path(__file__).resolve().parent / 'pico'

# Replace the Pico SDK hardware calls only. Run the real firmware parser, init,
# bus, SPI and rectangle code with a Linux pseudo-terminal as the CDC link.
MOCK = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "protocol.h"

#define GPIO_FUNC_SIO 0
#define GPIO_FUNC_SPI 1
#define SPI_CPOL_0 0
#define SPI_CPHA_0 0
#define SPI_MSB_FIRST 0
#define spi1 1
#define spi_init(...) ((void)0)
#define spi_deinit(...) ((void)0)
#define spi_set_format(...) ((void)0)
#define gpio_set_function(...) ((void)0)
#define gpio_disable_pulls(...) ((void)0)
#define busy_wait_at_least_cycles(...) ((void)0)
#define busy_wait_us_32(...) ((void)0)
#define sleep_ms(...) ((void)0)
#define stdio_init_all() ((void)0)
#define stdio_usb_connected() true
#define tight_loop_contents() ((void)0)
#define time_us_32() 0
static struct { int (*in_chars)(char *, int); } stdio_usb;
static unsigned direction, output, chip, reg, idx, samples;
static void gpio_set_dir_in_masked(unsigned mask) { direction &= ~mask; }
static void gpio_set_dir_out_masked(unsigned mask) { direction |= mask; }
static void gpio_set_mask(unsigned mask) { output |= mask; }
static void gpio_clr_mask(unsigned mask) { output &= ~mask; }
static void gpio_put_masked(unsigned mask, unsigned v) {
    output = (output & ~mask) | (v & mask);
}
static void gpio_put(unsigned pin, unsigned v);
static unsigned gpio_get_all(void);
static void spi_write_read_blocking(int bus, const uint8_t *tx, uint8_t *rx, size_t n);

#define main firmware_main
#include "bridge.c"
#undef main

#define HIGH(pin) (!!(output & (1u << (pin))))
static void gpio_put(unsigned pin, unsigned v) {
    assert(direction & (1u << pin));
    if (pin == WR && !HIGH(WR) && v) {
        assert(!HIGH(CS) && HIGH(RD) && (direction & DB) == DB);
        unsigned data = output & DB;
        if (!HIGH(DC)) {reg = data; idx = 0;}
        fprintf(stderr, "%c%04x ", HIGH(DC) ? 'D' : 'C', data);
    }
    gpio_put_masked(1u << pin, v << pin);
}

static unsigned gpio_get_all(void) {
    assert(!HIGH(CS) && !HIGH(RD) && HIGH(WR) && HIGH(DC) && !(direction & DB));
    const uint8_t bf[] = {0, 2, 4, 0x94, 0x81, 0xff}, d3[] = {0, 0, 0x94, 0x88};
    assert((reg == 0x04 || reg == 0xbf || reg == 0xd3) && idx < (reg == 0xbf ? 6u : 4u));
    if (reg == 0xbf && chip == 9481) return bf[idx++];
    if (reg == 0xd3 && chip == 9488) return d3[idx++];
    assert(!(reg == 0xd3 && chip == 9481));
    ++idx;
    return 0;
}

static void spi_write_read_blocking(int bus, const uint8_t *tx, uint8_t *rx, size_t n) {
    assert(bus == 1 && n == 3 && !HIGH(T_CS) && HIGH(CS) && !tx[1] && !tx[2]);
    uint16_t v = 0;
    switch (tx[0]) {
        case 0xd1: v = 1234; break;
        case 0x91: v = 2900; break;
        case 0xb1: v = samples ? 0 : 500; break;
        case 0xc1: v = samples ? 4095 : 2200; break;
        case 0x90: ++samples; break;
        default: abort();
    }
    rx[1] = v >> 5;
    rx[2] = v << 3;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    chip = atoi(argv[1]);
    setbuf(stdout, NULL);
    Receiver r = {0};
    uint8_t b[9];
    panel_release();
    ssize_t n;
    while ((n = read(0, b, sizeof b)) > 0) receive(&r, b, n);
    assert(!r.n && !direction && !spi_enabled);
    return 0;
}
'''


class ProtocolTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        root = Path(tmp.name)
        for name in ('pico/stdlib.h', 'pico/stdio/driver.h', 'pico/stdio_usb.h', 'hardware/spi.h'):
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        cls.exe = root / 'adapter'
        subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-I',str(root),'-I',str(PICO),
                        str(PICO/'protocol.c'),'-x','c','-','-o',str(cls.exe)],
                       check=True, input=MOCK.encode())

    def exercise(self, chip):
        master, slave = pty.openpty()
        try:
            port = serial.Serial(os.ttyname(slave), 115200, timeout=1, write_timeout=1)
            adapter = subprocess.Popen([self.exe, chip], stdin=master, stdout=master, stderr=subprocess.PIPE)
        finally:
            os.close(master)
            os.close(slave)
        try:
            with port:
                panel = Panel(port)
                if chip == '0':
                    with self.assertRaisesRegex(RuntimeError, 'positive ID'):
                        panel.probe()
                else:
                    self.assertEqual(panel.probe(), chip)
                    with self.assertRaisesRegex(IOError, 'inactive'):
                        panel.touch()
                    panel.request(2, bytes([int(chip[-2:], 16), ROTATION[chip]]))
                    self.assertEqual(panel.touch(), (1234, 2900))
                    self.assertIsNone(panel.touch())
                    # Corrupt the CRC in transit. No corresponding bus writes should occur.
                    write = port.write
                    port.write = lambda frame: write(frame[:-1] + bytes([frame[-1] ^ 1]))
                    image = np.array([[0xf800, 0x07e0], [0x001f, 0xffff]], dtype='>u2')
                    with self.assertRaisesRegex(IOError, 'crc'):
                        panel.rect(478, 318, image)
                    port.write = write
                    panel.rect(478, 318, image)
                panel.request(5)
        finally:
            try:
                _, trace = adapter.communicate(timeout=2)
            except subprocess.TimeoutExpired:
                adapter.kill()
                adapter.communicate()
                raise
            self.assertEqual(adapter.returncode, 0, trace)
        return trace.decode().strip()

    def test_panel_profiles(self):
        rectangle = ('C002a D0001 D00de D0001 D00df C002b D0001 D003e D0001 D003f '
                     'C002c Df800 D07e0 D001f Dffff')
        for chip, orientation in [('9481','D0028'), ('9488','D0068')]:
            with self.subTest(chip=chip):
                trace = self.exercise(chip)
                self.assertTrue(trace.startswith('C0004 C00bf '))
                self.assertIn('C0036 ' + orientation + ' C003a D0055', trace)
                self.assertEqual('C00d3' in trace, chip == '9488')
                self.assertTrue(trace.endswith(rectangle), trace)
                self.assertEqual(trace.count(rectangle), 1)

    def test_open_bus(self):
        self.assertEqual(self.exercise('0'), 'C0004 C00bf C00d3')


if __name__ == '__main__':
    unittest.main()
