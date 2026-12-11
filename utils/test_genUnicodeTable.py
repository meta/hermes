# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

import unittest
from unittest.mock import patch

from genUnicodeTable import UnicodeProperties, decode_range_block


def encode_block(ranges):
    properties = UnicodeProperties()
    properties.mark_range_pool("Test", "Property", ranges)
    data, _, _ = properties.encode_range_pool()
    return data


class RangePoolTest(unittest.TestCase):
    def test_packed_and_fallback_boundaries(self):
        for ranges, expected in (
            ([], [0]),
            ([(0, 0)], [0, 1]),
            ([(15, 21)], [0, 0x7F]),
            ([(15, 22)], [0, 0x8F, 7]),
            ([(0, 8)], [0, 0x80, 8]),
            ([(63, 63)], [0, 0xBF, 0]),
            ([(64, 64)], [0, 0xC0, 1, 0]),
            ([(0x10FF80, 0x10FFFF)], [0, 0xC0, 0xFE, 0x87, 1, 0x7F]),
        ):
            with self.subTest(ranges=ranges):
                data = encode_block(ranges)
                self.assertEqual(data, expected)
                self.assertEqual(decode_range_block(data), ranges)

    def test_rejects_incorrect_round_trip(self):
        with patch("genUnicodeTable.encode_uleb128", return_value=[0]):
            with self.assertRaisesRegex(ValueError, "Test: Property"):
                encode_block([(0, 8)])

    def test_rejects_malformed_blocks(self):
        for data in ([], [1], [0, 0], [0, 0x80], [0, 0x80] + [0xFF] * 5):
            with self.subTest(data=data), self.assertRaises(ValueError):
                decode_range_block(data)


if __name__ == "__main__":
    unittest.main()
