"""Display-only preview gates; no simulator needed for these tests."""
from pathlib import Path
from unittest.mock import patch
import unittest
from hf_antenna_preview import prepare


class PreviewTests(unittest.TestCase):
    def data(self, path, soil=False):
        phi = 90 if path.name.startswith("dipole") else 0
        return {(phi, e): (-999.99 if e == 90 else 1.0) for e in range(91)}

    def test_tables_and_null_floor(self):
        with patch("hf_antenna_preview.read_pattern", side_effect=self.data):
            tables = prepare(Path("unused"))
        self.assertEqual(len(tables), 4)
        for values in tables.values():
            self.assertEqual(len(values), 91)
            self.assertEqual(values[0], 100)
            self.assertEqual(values[90], -12000)

    def test_nonconverged_rejected(self):
        with patch("hf_antenna_preview.read_pattern", side_effect=self.data), \
             patch("hf_antenna_preview.convergence", return_value=.11):
            with self.assertRaises(ValueError):
                prepare(Path("unused"))

    def test_wrong_cut_rejected(self):
        with patch("hf_antenna_preview.read_pattern", return_value={(45,e): 1 for e in range(91)}):
            with self.assertRaises(ValueError):
                prepare(Path("unused"))


if __name__ == "__main__":
    unittest.main()
