#!/usr/bin/env python3
"""Tests of the app lab's log_id (pp_app_lab.py): an id as the app's log lines carry it.

  python3 -m unittest discover -s scripts/test -p '*_test.py'

The cases are pp-cpp-common's own for logging::LogId (tests/log_text_test.cpp), so a scenario looks for the text the
app writes. Standard library only; needs no lab.
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import pp_app_lab as lab  # noqa: E402


class LogIdTest(unittest.TestCase):
    def test_an_id_keeps_its_first_eight_characters(self):
        self.assertEqual(lab.log_id("0123456789abcdef"), "01234567")
        self.assertEqual(lab.log_id("ABCDEFGHIJ"), "ABCDEFGH")
        self.assertEqual(lab.log_id("short"), "short")
        self.assertEqual(lab.log_id(""), "")

    def test_a_kind_prefix_is_kept_whole_and_not_counted(self):
        self.assertEqual(lab.log_id("account:0123456789abcdef"), "account:01234567")
        self.assertEqual(lab.log_id("relay:abcdefghijk"), "relay:abcdefgh")
        self.assertEqual(lab.log_id("pp-node-1:abcdefghijk"), "pp-node-1:abcdefgh")
        self.assertEqual(lab.log_id("call:bb2c14e3-3e70-4a51-9a3c-1f0e2d6b7c88"), "call:bb2c14e3")
        self.assertEqual(lab.log_id("12D3KooWQYhTNQdmr3ArTeUHRYzFg94BKyTkoWBDWez9kSCVe2Xo"), "12D3KooWQYhTNQdm")
        self.assertEqual(lab.log_id("16Uiu2HAmPLe7Mzm8TsYUubgCAW1aJoeFScxrLj8ppHFivPo97bUZ"), "16Uiu2HAmPLe7Mzm")
        self.assertEqual(lab.log_id("QmdyKbzCabcdefghijklmnop"), "QmdyKbzCab")
        self.assertEqual(lab.log_id("account:"), "account:")
        self.assertEqual(lab.log_id("12D3KooW"), "12D3KooW")

    def test_what_is_no_kind_prefix(self):
        self.assertEqual(lab.log_id("Account:0123456789"), "Account:")
        self.assertEqual(lab.log_id("1kind:0123456789"), "1kind:01")
        self.assertEqual(lab.log_id("abcdefghijklmnopq:0123"), "abcdefgh")
        self.assertEqual(lab.log_id("a b:0123456789"), "a b:0123")
        self.assertEqual(lab.log_id("Qx0123456789"), "Qx012345")


if __name__ == "__main__":
    unittest.main()
