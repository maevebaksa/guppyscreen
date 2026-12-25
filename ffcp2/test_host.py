import os
import unittest

import numpy as np

from bridge import W, H, POINTS, Screen, changes, fit, rgb565


class Tests(unittest.TestCase):
    def test_rgb565(self):
        buf = bytes([0,0,255,0, 0,255,0,0, 255,0,0,0]) * (W*H//3)
        self.assertEqual(rgb565(buf)[0,:3].tobytes(), bytes.fromhex('00 f8 e0 07 1f 00'))

    def test_dirty(self):
        a = np.zeros((H,W),dtype='<u2')
        b = a.copy()
        b[12:302,20:40] = 123
        b[-1,-1] = 234
        self.assertEqual(len(list(changes(b,None))),10)
        for x,y,band in changes(b,a):
            h,w = band.shape
            self.assertLessEqual(w*h,16384)
            a[y:y+h,x:x+w] = band
        self.assertTrue(np.array_equal(a,b))
        self.assertEqual(list(changes(b,a)),[])

    def test_calibration(self):
        raw = [(3700-10*y, 100+8*x) for x,y in POINTS]
        m = fit(raw)
        np.testing.assert_allclose([1700, 900, 1] @ m, [100, 200])
        with self.assertRaises(ValueError):
            fit(raw[:4] + [(400,200)])

    @unittest.skipUnless(os.getenv("FFCP2_TEST_XVFB") == "1", "only in an isolated Xvfb")
    def test_x11(self):
        s = Screen()
        gc = s.root.create_gc(foreground=0xff0000)
        s.root.fill_rectangle(gc, 13, 55, 82, 20)
        s.d.sync()
        image = s.frame()
        self.assertEqual(image[55,13],0xf800)
        self.assertEqual(image[55,12],0)
        m = fit([(100+x*6, 3500-y*10) for x,y in POINTS])
        for point in [None,(700,1500),(700,1500)]:
            s.pointer(point,m)
        pointer = s.root.query_pointer()
        self.assertTrue(pointer.mask & s.x.Button1Mask)
        self.assertEqual((pointer.root_x,pointer.root_y), (100,200))
        s.pointer(None,m)
        self.assertFalse(s.root.query_pointer().mask & s.x.Button1Mask)
        s.d.close()


if __name__ == '__main__':
    unittest.main()
