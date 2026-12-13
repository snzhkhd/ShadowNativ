import struct
import unittest
from tools.audio import decode


class DecoderTests(unittest.TestCase):
    def test_signed_nibbles(self):
        data = bytes([0, 1, 0x87]) + bytes(13)
        pcm, loop = decode(data)
        self.assertEqual(struct.unpack_from("<hh", pcm), (28672, -32768))
        self.assertEqual(len(pcm), 56)
        self.assertIsNone(loop)

    def test_loop_and_terminator(self):
        silence = bytes(16)
        loop_end = bytes([0, 7]) + bytes(14)
        loop_start = bytes([0, 6]) + bytes(14)
        pcm, loop = decode(silence + loop_start + loop_end + bytes([255])*16)
        self.assertEqual(loop, 28)
        self.assertEqual(pcm, bytes(112))

    def test_filter_history(self):
        pcm, _ = decode(bytes([16, 1, 1]) + bytes(13))
        self.assertEqual(struct.unpack_from("<hhh", pcm), (4096, 3840, 3600))

    def test_malformed_block(self):
        with self.assertRaises(ValueError):
            decode(bytes(15))
        with self.assertRaises(ValueError):
            decode(bytes([80])+bytes(15))
