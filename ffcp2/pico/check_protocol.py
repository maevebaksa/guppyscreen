"""Run the firmware parser against fragmented serial data and simulated panel I/O."""
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

HERE = Path(__file__).resolve().parent
MOCK = r'''
#include "protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int active, paints;
void panel_release(void) { active=0; }
void panel_id(uint8_t o[14]) {
    const uint8_t vector[14] = { 0,0,0,0, 0,0,0,0,0,0, 0,0,0x94,0x88 };
    memcpy(o, vector, sizeof vector);
    panel_release();
}
void panel_init(uint8_t chip, uint8_t rot) {
    assert((chip==0x88 && rot==0x68) || (chip==0x81 && rot==0x28));
    active=1;
}
void panel_pixels(unsigned x, unsigned y, unsigned w, unsigned h, const uint8_t *p) {
    assert(active);
    if (paints++==0) assert(x==479 && y==319 && w==1 && h==1 && word(p)==0xf800);
    else assert(w*h==MAX_PIXELS && word(p+2*(w*h-1))==0x5aa5);
}
void panel_touch(uint16_t o[4]) {
    assert(active);
    o[0]=1023; o[1]=4095; o[2]=428; o[3]=3150;
}
int main(void) {
    Receiver r={0};
    uint8_t b[71];
    size_t n, step=1;
    while ((n=fread(b,1,step,stdin))) {
        receive(&r,b,n);
        step=step%sizeof b+1;
    }
    disconnect(&r);
    assert(!active && paints==2);
}
'''

def frame(op, seq, payload=b''):
    data = struct.pack('<4sBBH', b'FCP2', op, seq, len(payload)) + payload
    return data + struct.pack('<I', zlib.crc32(data))

def check():
    pixel = struct.pack('<5H', 479, 319, 1, 1, 0xf800)
    full = struct.pack('<4H', 0, 0, 128, 128) + b'\xa5\x5a' * 16384
    corrupt = bytearray(frame(2, 3, b'\x88\x68'))
    corrupt[-1] ^= 1
    requests = [
        b'garbageFFCP' + frame(0, 0), frame(1, 1), frame(4, 2), corrupt,
        frame(3, 4, pixel), frame(2, 5, b'\x90\x68'), frame(2, 6, b'\x88\x00'),
        frame(2, 7, b'\x88\x68'), frame(3, 8, pixel), frame(4, 9),
        frame(3, 10, struct.pack('<5H', 480, 319, 1, 1, 0)), frame(3, 11, pixel[:-1]),
        frame(3, 12, full), frame(5, 13), frame(4, 14),
        frame(2, 15, b'\x81\x28'), frame(1, 16), frame(4, 17),
        b'FCP2\x03\x12\xff\xff', frame(99, 19), frame(0, 255), frame(2, 0, b'\x81\x28')[:-1]
    ]
    ids = '0 0 0 0 0 0 0 0 0 0 0 0 148 136'
    expected = [
        'OK 0 FFCP2 1', 'OK 1 ' + ids, 'ERR 2 inactive', 'ERR 3 crc', 'ERR 4 inactive',
        'ERR 5 profile', 'ERR 6 profile', 'OK 7', 'OK 8', 'OK 9 1023 4095 428 3150',
        'ERR 10 bounds', 'ERR 11 bounds', 'OK 12', 'OK 13', 'ERR 14 inactive', 'OK 15',
        'OK 16 ' + ids, 'ERR 17 inactive', 'ERR 18 length', 'ERR 19 format', 'OK 255 FFCP2 1'
    ]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp)/'check'
        subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','protocol.c',
                        '-x','c','-','-o',exe], cwd=HERE, input=MOCK.encode(), check=True)
        actual = subprocess.check_output([exe], input=b''.join(requests)).decode().splitlines()
        assert actual == expected, actual
    print(f'{len(requests)} parser cases passed, simulated hardware')

if __name__ == '__main__':
    check()
