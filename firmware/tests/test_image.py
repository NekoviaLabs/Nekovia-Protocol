import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import image

def sample(base,size=64):
    return struct.pack("<II",0x20020000,base+9)+b"\x00"*(size-8)

class ImageTest(unittest.TestCase):
    def test_roundtrip(self):
        raw=sample(image.APP_BASE,65)
        body,crc=image.unpack(image.pack(raw))
        self.assertEqual(body[:65],raw)
        self.assertEqual(len(body)%4,0)
        self.assertIsInstance(crc,int)
    def test_bad_crc(self):
        buf=bytearray(image.pack(sample(image.APP_BASE)))
        buf[-1]^=1
        with self.assertRaises(ValueError):image.unpack(buf)
    def test_wrong_board(self):
        buf=bytearray(image.pack(sample(image.APP_BASE)))
        buf[8]^=1
        with self.assertRaises(ValueError):image.unpack(buf)
    def test_wrong_link_address(self):
        with self.assertRaises(ValueError):image.pack(sample(image.BOOT_BASE))
    def test_outsize(self):
        with self.assertRaises(ValueError):image.pack(sample(image.APP_BASE,image.MAX+4))
    def test_factory(self):
        boot=sample(image.BOOT_BASE)
        app=sample(image.APP_BASE)
        result=image.factory(boot,app)
        self.assertEqual(len(result),image.APP_END-image.BOOT_BASE)
        self.assertEqual(result[:len(boot)],boot)
        self.assertEqual(result[0x10000:0x10000+len(app)],app)
        self.assertEqual(result[-32:],image.manifest(app))
    def test_invalid_stack(self):
        data=bytearray(sample(image.APP_BASE))
        struct.pack_into("<I",data,0,0xdeadbeef)
        with self.assertRaises(ValueError):image.pack(data)
    def test_truncate(self):
        with self.assertRaises(ValueError):image.unpack(image.pack(sample(image.APP_BASE))[:-4])
