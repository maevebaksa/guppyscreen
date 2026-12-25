#include "protocol.h"
#include <stdbool.h>
#include <stdio.h>

// There is one USB link and one panel. Never execute a partial frame.
static bool ready;

static uint32_t crc32(const uint8_t *p, size_t n) {
    static uint32_t table[256];
    if (!table[1]) {
        for (unsigned k = 0; k < 256; ++k) {
            uint32_t c = k;
            for (unsigned i = 0; i < 8; ++i)
                c = (c >> 1) ^ ((c & 1) ? 0xedb88320u : 0);
            table[k] = c;
        }
    }
    uint32_t c = ~0u;
    while (n--) c = table[(uint8_t)(c ^ *p++)] ^ (c >> 8);
    return ~c;
}

static void dispatch(const uint8_t *frame) {
    unsigned op = frame[4], seq = frame[5], len = word(frame + 6);
    const uint8_t *p = frame + 8, *tail = p + len;
    if (crc32(frame, len + 8) != (word(tail) | (uint32_t)word(tail + 2) << 16)) {
        printf("ERR %u crc\n", seq);
        return;
    }
    if (op > 5 || (op == 3 ? len < 8 : len != (op == 2 ? 2u : 0u))) {
        printf("ERR %u format\n", seq);
        return;
    }
    if ((op == 3 || op == 4) && !ready) {
        printf("ERR %u inactive\n", seq);
        return;
    }
    switch (op) {
    case 0:
        printf("OK %u FFCP2 1\n", seq);
        return;
    case 1: {
        uint8_t ids[14];
        ready = false;
        panel_id(ids);
        printf("OK %u", seq);
        for (unsigned i = 0; i < 14; ++i) printf(" %u", (unsigned)ids[i]);
        printf("\n");
        return;
    }
    case 2:
        if ((p[0] != 0x81 && p[0] != 0x88) || (p[1] & 0x37) != 0x20) {
            printf("ERR %u profile\n", seq);
            return;
        }
        panel_init(p[0], p[1]);
        ready = true;
        break;
    case 3: {
        unsigned x = word(p), y = word(p + 2), w = word(p + 4), h = word(p + 6);
        if (!w || !h || x + w > 480 || y + h > 320 || 8 + 2 * w * h != len) {
            printf("ERR %u bounds\n", seq);
            return;
        }
        panel_pixels(x, y, w, h, p + 8);
        break;
    }
    case 4: {
        uint16_t t[4];
        panel_touch(t);
        printf("OK %u %u %u %u %u\n", seq, (unsigned)t[0], (unsigned)t[1],
               (unsigned)t[2], (unsigned)t[3]);
        return;
    }
    case 5:
        panel_release();
        ready = false;
        break;
    }
    printf("OK %u\n", seq);
}

void receive(Receiver *r, const uint8_t *data, size_t n) {
    while (n--) {
        uint8_t b = *data++;
        if (r->n < 4 && b != "FCP2"[r->n]) {
            r->n = 0;
            if (b != 'F') continue;
        }
        r->buf[r->n++] = b;
        if (r->n == 8) {
            unsigned len = word(r->buf + 6);
            if (len > MAX_PAYLOAD) {
                printf("ERR %u length\n", (unsigned)r->buf[5]);
                r->n = 0;
            } else r->end = 12u + len;
        } else if (r->n > 8 && r->n == r->end) {
            dispatch(r->buf);
            r->n = 0;
        }
    }
}

void disconnect(Receiver *r) {
    r->n = 0;
    if (ready) panel_release();
    ready = false;
}
