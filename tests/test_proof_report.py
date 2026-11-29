"""Tests for tools/proof_report.py (plan Task 10)."""
import os
import unittest

from tools.proof_report import render

FIX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures", "proof")


class ProofReport(unittest.TestCase):
    def setUp(self):
        self.md = render(os.path.join(FIX, "proof-protected.json"),
                         os.path.join(FIX, "proof-unprotected.json"))

    def test_both_modes_present(self):
        self.assertIn("Protected", self.md)
        self.assertIn("Unprotected", self.md)

    def test_misses_and_p99_shown(self):
        self.assertIn("431", self.md)       # unprotected misses
        self.assertIn("48,211", self.md)    # unprotected worst case
        self.assertIn("255", self.md)       # protected p99

    def test_qemu_label(self):
        self.assertIn("relative, QEMU TCG, not hardware", self.md)

    def test_comparison_labelled_deliberate(self):
        self.assertIn("deliberate comparison", self.md)

    def test_miss_rate(self):
        self.assertIn("3.65%", self.md)     # 431 / 11800
