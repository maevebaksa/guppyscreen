#!/usr/bin/env python3
"""Creator Pro 2 USB panel adapter. No Klipper, G-code or printer serial access."""
import argparse
from contextlib import contextmanager
import json
from pathlib import Path
import struct
import time
import zlib

import numpy as np
import serial

W, H = 480, 320
POINTS = [(40, 40), (439, 40), (439, 279), (40, 279), (240, 160)]
ROTATION = {"9481": 0x28, "9488": 0x68}


class Panel:
    def __init__(self, port):
        self.port = port
        self.seq = 0
        if self.request(0) != ['FFCP2', '1']:
            raise RuntimeError('Not an FFCP2 v1 adapter')

    def request(self, op, payload=b''):
        self.seq = (self.seq + 1) & 255
        msg = struct.pack('<4sBBH', b'FCP2', op, self.seq, len(payload)) + payload
        frame = msg + struct.pack('<I', zlib.crc32(msg))
        if self.port.write(frame) != len(frame):
            raise IOError('Short USB write')
        line = self.port.read_until(b'\n', 160)
        parts = line.decode('ascii').split()
        if not line.endswith(b'\n') or parts[:2] != ['OK', str(self.seq)]:
            raise IOError(f'USB timeout or invalid acknowledgement {line!r}')
        return parts[2:]

    def probe(self):
        ids = bytes(map(int, self.request(1)))
        if len(ids) != 14:
            raise IOError('ID read length')
        print('04', ids[:4].hex(' '), ' BF', ids[4:10].hex(' '), ' D3', ids[10:].hex(' '))
        if ids[7:9] == b'\x94\x81':
            return '9481'
        if ids[12:14] == b'\x94\x88':
            return '9488'
        raise RuntimeError('No positive ID. Check ribbon, RD, data order, power and logic levels.')

    def rect(self, x, y, data):
        h, w = data.shape
        if not (0 <= x < x+w <= W and 0 <= y < y+h <= H and w*h <= 16384):
            raise ValueError('Invalid rectangle')
        self.request(3, struct.pack('<4H', x, y, w, h) + data.astype('<u2', copy=False).tobytes())

    def touch(self):
        x, y, z1, z2 = map(int, self.request(4))
        if not all(0 <= i < 4096 for i in (x, y, z1, z2)):
            raise IOError('Invalid ADC sample')
        if 100 < z1 <= z2 < 4095 and z2-z1 < 3900 and 0 < x < 4095 and 0 < y < 4095:
            return x, y
        return None


def rgb565(bgra):
    rgb = np.frombuffer(bgra, dtype='<u4').reshape(H, W)
    return (((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x07e0) |
            ((rgb >> 3) & 0x1f)).astype('<u2')


def changes(frame, previous):
    # Each band fits one request. Trim unchanged rows and columns around its dirty region.
    for top in range(0, H, 32):
        band = frame[top:top+32]
        if previous is None:
            yield 0, top, band
            continue
        changed = band != previous[top:top+32]
        rows = np.flatnonzero(changed.any(axis=1))
        if len(rows):
            cols = np.flatnonzero(changed.any(axis=0))
            yield int(cols[0]), top + int(rows[0]), band[rows[0]:rows[-1]+1,cols[0]:cols[-1]+1]


def render(panel, frame):
    for x, y, band in changes(frame, None):
        panel.rect(x, y, band)


def fit(raw):
    design = np.column_stack((raw, np.ones(len(POINTS))))
    matrix, _, rank, _ = np.linalg.lstsq(design, POINTS, rcond=None)
    error = np.linalg.norm(design @ matrix - POINTS, axis=1)
    if rank != 3 or np.max(error) > 12 or np.linalg.norm(matrix[:2]) > 0.55:
        raise ValueError('Unstable touch calibration. Check wiring and repeat.')
    return matrix


def calibrate(panel):
    samples = []
    for x, y in POINTS:
        image = np.zeros((H, W), dtype='<u2')
        image[y-2:y+3, x-17:x+18] = 0xffff
        image[y-17:y+18, x-2:x+3] = 0xffff
        render(panel, image)
        print(f'Release, then hold cross at {x}, {y} until it moves.', flush=True)
        idle, pressed = 0, []
        end = time.monotonic() + 40
        while time.monotonic() < end:
            time.sleep(.02)
            point = panel.touch()
            if point is None:
                idle += 1
                pressed.clear()
            elif idle < 4:
                idle = 0
            else:
                pressed.append(point)
                if len(pressed) >= 8:
                    if np.ptp(pressed[-8:], axis=0).max() < 120:
                        samples.append(np.median(pressed[-8:], axis=0))
                        break
        else:
            raise TimeoutError('No stable touch')
    return fit(samples)


class Screen:
    def __init__(self):
        from Xlib import X, display
        from Xlib.ext import xtest
        self.x, self.xtest = X, xtest
        self.d = display.Display()
        s = self.d.screen()
        self.root = s.root
        if (s.width_in_pixels, s.height_in_pixels, s.root_depth) != (W, H, 24):
            raise RuntimeError('Requires a dedicated 480x320x24 X display')
        if not self.d.has_extension('XTEST'):
            raise RuntimeError('XTEST unavailable')
        self.down = False
        self.armed = False
        self.last = None

    def frame(self):
        return rgb565(self.root.get_image(0, 0, W, H, self.x.ZPixmap, 0xffffffff).data)

    def release(self):
        if self.down:
            self.xtest.fake_input(self.d, self.x.ButtonRelease, 1)
            self.d.sync()
        self.down = False
        self.last = None

    def pointer(self, point, matrix):
        if point is None:
            self.release()
            self.armed = True
            return
        if not self.armed:
            return
        v = np.array([*point, 1.]) @ matrix
        if np.any(v < -8) or np.any(v > [W+7,H+7]):
            self.release()
            self.armed = False
            return
        # Require two consistent samples before clicking.
        prev, self.last = self.last, v
        if not self.down and (prev is None or np.linalg.norm(v-prev) > 10):
            return
        px, py = np.clip(np.rint(v), 0, [W-1,H-1]).astype(int)
        self.xtest.fake_input(self.d, self.x.MotionNotify, x=int(px), y=int(py))
        if not self.down:
            self.xtest.fake_input(self.d, self.x.ButtonPress, 1)
            self.down = True
        self.d.sync()


def mirror(panel, screen, matrix):
    previous = None
    try:
        while True:
            start = time.monotonic()
            image = screen.frame()
            for x, y, band in changes(image, previous):
                panel.rect(x, y, band)
                # Discard presses during initial/full page transfers.
                if matrix is not None and previous is not None and screen.down:
                    screen.pointer(panel.touch(), matrix)
            previous = image
            if matrix is not None:
                screen.pointer(panel.touch(), matrix)
            time.sleep(max(0, .033 - (time.monotonic() - start)))
    finally:
        screen.release()


@contextmanager
def opened(device):
    with serial.Serial(device, 115200, timeout=2, write_timeout=2, exclusive=True) as port:
        port.dtr = True
        time.sleep(.65)
        port.reset_input_buffer()
        panel = Panel(port)
        try:
            yield panel
        finally:
            panel.request(5)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('device', help='USB device for the dedicated Pico, never the printer')
    p.add_argument('mode', choices=['ping','probe','bars','calibrate','check','view','run'])
    p.add_argument('--cal', type=Path, default=Path.home()/'.ffcp2-touch.json')
    p.add_argument('--madctl', type=lambda v:int(v,0), choices=[0x20,0x28,0x60,0x68,0xa0,0xa8,0xe0,0xe8])
    p.add_argument('--wiring-verified', action='store_true',
                   help='I verified P1 pinout, supply, logic levels and isolation')
    args = p.parse_args()
    if args.mode != 'ping' and not args.wiring_verified:
        p.error('Even probe drives the bus. Verify the hardware before --wiring-verified.')
    with opened(args.device) as panel:
        print('FFCP2 USB bridge v1')
        if args.mode == 'ping':
            return
        chip = panel.probe()
        if panel.probe() != chip:
            raise RuntimeError('Inconsistent controller ID')
        print('Detected ILI' + chip)
        if args.mode == 'probe':
            return
        rotation = args.madctl if args.madctl is not None else ROTATION[chip]
        if rotation & 0x37 != 0x20:
            p.error('Invalid landscape MADCTL')
        matrix = None
        if args.mode in ('run','check'):
            cal = json.loads(args.cal.read_text())
            matrix = np.asarray(cal['affine'], dtype=float)
            if (cal['chip'] != chip or cal['madctl'] != rotation or matrix.shape != (3,2)
                    or not np.isfinite(matrix).all()):
                raise RuntimeError('Recalibrate touch for this panel and orientation')
        panel.request(2, bytes([int(chip[-2:],16),rotation]))
        if args.mode == 'bars':
            bars = np.repeat(np.array([[0xf800,0x07e0,0x001f,0xffff,0]], dtype='<u2'),W//5,1)
            img = np.repeat(bars,H,0)
            img[:20,:20] = 0xffe0
            render(panel,img)
            time.sleep(15)
        elif args.mode == 'check':
            render(panel, np.zeros((H,W), dtype='<u2'))
            print('Touch all four corners and center. Ctrl-C to exit. No clicks or G-code.')
            last = None
            while True:
                point = panel.touch()
                if point is None:
                    if last is not None:
                        print('Released', flush=True)
                        last = None
                else:
                    x, y = np.rint(np.array([*point, 1.]) @ matrix).astype(int)
                    if last != (x, y):
                        print('Touch', x, y, flush=True)
                        last = x, y
                        if 0 <= x < W and 0 <= y < H:
                            panel.rect(max(0,min(W-7,x-3)), max(0,min(H-7,y-3)),
                                       np.full((7,7),0xffff,dtype='<u2'))
                time.sleep(.03)
        elif args.mode == 'calibrate':
            result = dict(chip=chip,madctl=rotation,affine=calibrate(panel).tolist())
            args.cal.write_text(json.dumps(result)+'\n')
            print('Saved', args.cal)
        else:
            mirror(panel, Screen(), matrix)


if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        pass
