#pragma once
#include <stdint.h>
#include <stddef.h>

#define MAX_PIXELS 16384u
#define MAX_PAYLOAD (8u + MAX_PIXELS * 2u)

typedef struct {
    uint8_t buf[8u + MAX_PAYLOAD + 4u];
    uint32_t n, end;
} Receiver;

static inline uint16_t word(const uint8_t *p) {
    return p[0] | ((uint16_t)p[1] << 8);
}

void receive(Receiver *r, const uint8_t *data, size_t n);
void disconnect(Receiver *r);

// Implemented by the board or test harness
void panel_id(uint8_t out[14]);
void panel_init(uint8_t chip, uint8_t rotation);
void panel_pixels(unsigned x, unsigned y, unsigned w, unsigned h, const uint8_t *p);
void panel_touch(uint16_t out[4]);
void panel_release(void);
