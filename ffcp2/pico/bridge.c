#include "protocol.h"
#include "pico/stdlib.h"
#include "pico/stdio/driver.h"
#include "pico/stdio_usb.h"
#include "hardware/spi.h"

enum { CS = 16, DC, WR, RD, RESET, T_CS = 22, SCK = 26, MOSI, MISO };
#define DB 0xffffu
#define CTRL ((1u << CS) | (1u << DC) | (1u << WR) | (1u << RD) | (1u << RESET))
#define PINS (DB | CTRL | (1u << T_CS) | (7u << SCK))
static bool spi_enabled;

void panel_release(void) {
    if (spi_enabled) {
        gpio_put(T_CS, 1);
        spi_deinit(spi1);
        spi_enabled = false;
    }
    gpio_set_dir_in_masked(PINS);
    for (unsigned i = 0; i <= MISO; i++) {
        if (!(PINS & (1u << i))) continue;
        gpio_set_function(i, GPIO_FUNC_SIO);
        gpio_disable_pulls(i);
    }
}

static void reset_panel(void) {
    panel_release();
    // Preload inactive levels before enabling drivers. External pull-ups keep
    // CS, RD, WR, RESET and T_CS inactive while USB is disconnected.
    gpio_set_mask(CTRL | (1u << T_CS));
    gpio_set_dir_out_masked(CTRL | (1u << T_CS));
    sleep_ms(5);
    gpio_put(RESET, 0);
    sleep_ms(20);
    gpio_put(RESET, 1);
    sleep_ms(150);
    gpio_clr_mask(DB);
    gpio_set_dir_out_masked(DB);
}

// At default 125 MHz, >=12 cycles gives >=96 ns at each phase.
// The display latches data on WR rising. Keep RD high whenever DB is driven.
static inline void put16(uint16_t v) {
    gpio_put_masked(DB, v);
    gpio_put(WR, 0);
    busy_wait_at_least_cycles(12);
    gpio_put(WR, 1);
    busy_wait_at_least_cycles(12);
}

static void command(uint8_t reg) {
    gpio_put(DC, 0);
    busy_wait_at_least_cycles(12);
    put16(reg);
    gpio_put(DC, 1);
    busy_wait_at_least_cycles(12);
}

static void read_reg(uint8_t reg, uint8_t *dst, unsigned n) {
    gpio_put(CS, 0);
    command(reg);
    gpio_set_dir_in_masked(DB);
    busy_wait_us_32(2);
    for (unsigned i = 0; i < n; ++i) {
        gpio_put(RD, 0);
        busy_wait_us_32(2);
        dst[i] = (uint8_t)gpio_get_all();
        gpio_put(RD, 1);
        busy_wait_us_32(2);
    }
    gpio_put(CS, 1);
    busy_wait_us_32(2);
    gpio_set_dir_out_masked(DB);
}

void panel_id(uint8_t out[14]) {
    reset_panel();
    read_reg(0x04, out, 4);
    read_reg(0xbf, out + 4, 6);
    // D3 is a power-control register on 9481. Never request ID4 after
    // an affirmative 9481 response. Preserve the fixed host response size.
    if (out[7] == 0x94 && out[8] == 0x81) {
        for (int i = 10; i < 14; ++i) out[i] = 0;
    } else {
        read_reg(0xd3, out + 10, 4);
    }
    panel_release();
}

static void send_bytes(const uint8_t *bytes, unsigned count) {
    command(bytes[0]);
    for (unsigned i = 1; i < count; ++i) put16(bytes[i]);
}
#define SEND(...) send_bytes((const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

// Register settings for the two FFCP2 display variants in FlashForge v1.8.
// These are panel parameters, not executable printer firmware.
static void setup_9488(uint8_t rotation) {
    SEND(0x11);
    sleep_ms(150);
    SEND(0xe0,0x00,0x0e,0x15,0x06,0x13,0x09,0x3a,0xac,0x4f,0x05,0x0d,0x0b,0x33,0x3b,0x0f);
    SEND(0xe1,0x00,0x0e,0x16,0x05,0x13,0x08,0x3b,0x9a,0x50,0x0a,0x13,0x0f,0x31,0x36,0x0f);
    SEND(0xc0,0x10,0x10);
    SEND(0xc1,0x44);
    SEND(0xc5,0x00,0x10,0x80);
    SEND(0x36,rotation);
    SEND(0x3a,0x55);
    SEND(0x21);
    SEND(0xb0,0x00);
    SEND(0xb1,0xb0);
    SEND(0xb4,0x02);
    SEND(0xb6,0x02,0x22);
    SEND(0xb7,0xc6);
    SEND(0xbe,0x00,0x04);
    SEND(0xe9,0x00);
    SEND(0xf7,0xa9,0x51,0x2c,0x82);
    SEND(0x11);
    sleep_ms(150);
    SEND(0x21);
    SEND(0x29);
    sleep_ms(30);
}

static void window(unsigned x, unsigned y, unsigned w, unsigned h) {
    unsigned xe = x + w - 1, ye = y + h - 1;
    SEND(0x2a,x >> 8,x,xe >> 8,xe);
    SEND(0x2b,y >> 8,y,ye >> 8,ye);
}

static void setup_9481(uint8_t rotation) {
    SEND(0xff); SEND(0xff);
    sleep_ms(15);
    for (int i = 0; i < 4; ++i) SEND(0xff);
    sleep_ms(15);
    SEND(0xb0,0);
    SEND(0x11);
    sleep_ms(150);
    SEND(0xb3,0x02,0,0,0);
    SEND(0xc0,0x10,0x3b,0x00,0x02,0x00,0x01);
    SEND(0xc1,0x10,0x10,0x08);
    SEND(0xc6,0);
    SEND(0xc8,0x03,0x03,0x13,0x5c,0x08,0x1f,0x14,0x08,0x00,0x21,0x08,0x00);
    SEND(0x35,0);
    SEND(0x36,rotation);
    SEND(0x3a,0x55);
    SEND(0x44,0x00,0x01);
    SEND(0xd0,0x07,0x07,0x1d);
    SEND(0xd1,0x00,0x03,0x00);
    SEND(0xd2,0x03,0x14,0x04);
    SEND(0x29);
    sleep_ms(30);
    window(0,0,480,320);
    SEND(0xb4,0);
    sleep_ms(30);
    SEND(0x21);
    SEND(0x2c);
}

void panel_init(uint8_t chip, uint8_t rotation) {
    reset_panel();
    gpio_put(CS, 0);
    busy_wait_us_32(2);
    if (chip == 0x81) setup_9481(rotation);
    else setup_9488(rotation);
    gpio_put(CS, 1);
    spi_init(spi1, 1000000);
    spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(SCK, GPIO_FUNC_SPI);
    gpio_set_function(MOSI, GPIO_FUNC_SPI);
    gpio_set_function(MISO, GPIO_FUNC_SPI);
    spi_enabled = true;
}

void panel_pixels(unsigned x, unsigned y, unsigned w, unsigned h, const uint8_t *p) {
    gpio_put(CS, 0);
    window(x, y, w, h);
    command(0x2c);
    for (unsigned n = w * h; n; --n, p += 2) put16(word(p));
    gpio_put(CS, 1);
}

static uint16_t adc(uint8_t control) {
    uint8_t tx[] = {control, 0, 0}, rx[3];
    spi_write_read_blocking(spi1, tx, rx, sizeof tx);
    return (((uint16_t)rx[1] << 8 | rx[2]) >> 3) & 4095;
}

static uint16_t filtered(uint8_t cmd) {
    // Leave the ADC powered while sampling and drop the initial conversion.
    adc(cmd | 1);
    uint16_t a = adc(cmd | 1), b = adc(cmd | 1), c = adc(cmd | 1);
    if (a > b) { uint16_t tmp = a; a = b; b = tmp; }
    return c < a ? a : c > b ? b : c;
}

void panel_touch(uint16_t out[4]) {
    gpio_put(T_CS, 0);
    busy_wait_us_32(2);
    out[0] = filtered(0xd0);
    out[1] = filtered(0x90);
    out[2] = filtered(0xb0);
    out[3] = filtered(0xc0);
    adc(0x90);  // PD1:PD0 = 00, restore standby and PENIRQ
    gpio_put(T_CS, 1);
}

int main(void) {
    static Receiver r;
    char chunk[256];
    uint32_t last = 0;
    panel_release();
    stdio_init_all();
    while (true) {
        if (!stdio_usb_connected()) {
            disconnect(&r);
            sleep_ms(5);
            continue;
        }
        int n = stdio_usb.in_chars(chunk, sizeof chunk);
        uint32_t now = time_us_32();
        if (r.n && (uint32_t)(now - last) >= 500000u) r.n = 0;
        if (n > 0) {
            last = now;
            receive(&r, (const uint8_t *)chunk, n);
        } else tight_loop_contents();
    }
}
