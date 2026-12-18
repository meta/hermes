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
            ([(15, 20)], [0, 0x7E]),
            ([(15, 21)], [0, 0x8F, 6]),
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

    def test_run_threshold_and_multibyte_count(self):
        for count, expected in (
            (2, [0, 9, 9]),
            (3, [0, 0x7F, 3]),
            (128, [0, 0x7F, 0x80, 1]),
        ):
            with self.subTest(count=count):
                ranges = [(cp, cp) for cp in range(1, 2 * count, 2)]
                ranges.append((2 * count + 1, 2 * count + 2))
                data = encode_block(ranges)
                self.assertEqual(data, expected + [10])
                self.assertEqual(decode_range_block(data), ranges)

    def test_rejects_truncated_or_invalid_run_length(self):
        for data in ([0, 0x7F], [0, 0x7F, 2], [0, 0x7F, 0xFF, 0xFF, 0x7F]):
            with self.subTest(data=data), self.assertRaises(ValueError):
                decode_range_block(data)

    def test_rejects_incorrect_run_round_trip(self):
        with patch("genUnicodeTable.encode_uleb128", return_value=[4]):
            with self.assertRaisesRegex(ValueError, "Test: Property"):
                encode_block([(1, 1), (3, 3), (5, 5)])


if __name__ == "__main__":
    unittest.main()
