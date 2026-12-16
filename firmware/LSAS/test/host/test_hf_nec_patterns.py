import tempfile
from pathlib import Path
import unittest
from hf_nec_patterns import read_pattern, convergence, type13


class PatternTests(unittest.TestCase):
    def report(self, rows=None, frequency="14.1", ground="PERFECT GROUND", soil=False):
        if rows is None:
            rows = [f"{theta:.2f} 0.00 1.00 -999.99 1.00 0.00 0.00 LINEAR 1.0 0.0 0.0 0.0"
                    for theta in range(91)]
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "pattern.out"
            path.write_text(f"FREQUENCY= {frequency} MHZ\n{ground}\nRADIATION PATTERNS\n" +
                            "\n".join(rows) + "\nDATA CARD\n")
            return read_pattern(path, soil=soil)

    def test_soil_assumptions(self):
        ground = "FINITE GROUND.  SOMMERFELD SOLUTION\nRELATIVE DIELECTRIC CONST.= 13.000\nCONDUCTIVITY= 5.000E-03 MHOS/METER"
        self.assertEqual(len(self.report(ground=ground, soil=True)), 91)
        for bad in ("PERFECT GROUND", ground.replace("13.000", "4.000"),
                    ground.replace("5.000E-03", "1.000E-03")):
            with self.assertRaises(ValueError):
                self.report(ground=bad, soil=True)

    def test_complete(self):
        self.assertEqual(len(self.report()), 91)

    def test_missing(self):
        with self.assertRaises(ValueError):
            self.report([])

    def test_wrong_frequency(self):
        with self.assertRaises(ValueError):
            self.report(frequency="7.1")

    def test_duplicate(self):
        rows = ["0.00 0.00 1 1 1 0 0 LINEAR 1 0 1 0"] * 2
        with self.assertRaises(ValueError):
            self.report(rows)

    def test_invalid_gain(self):
        with self.assertRaises(ValueError):
            self.report(["0.00 0.00 1 1 nan 0 0 LINEAR 1 0 1 0"])

    def test_null_missing_sense(self):
        rows = [f"{theta:.2f} 0.00 -999.99 -999.99 -999.99 0 0 1 0 1 0" for theta in range(91)]
        self.assertEqual(self.report(rows)[0, 0], -999.99)

    def test_export_direction(self):
        gains = {(a, e): a + e * .001 for a in range(360) for e in range(91)}
        lines = type13(gains, "pilot", broadside_phi=90).splitlines()
        self.assertTrue(lines[6].startswith("0 90.000"))
        self.assertTrue(lines[6 + 270 * 10].startswith("270 0.000"))
        with self.assertRaises(ValueError):
            type13({(0, 0): 1}, "incomplete")

    def test_convergence(self):
        self.assertAlmostEqual(convergence({(0, 0): 1}, {(0, 0): 1.01}), .01)
        with self.assertRaises(ValueError):
            convergence({}, {})
        with self.assertRaises(ValueError):
            convergence({(0, 0): 1}, {(0, 1): 1})

    def test_exact_band_export(self):
        gains = {(a, e): 0.0 for a in range(360) for e in range(91)}
        for frequency in (7.1, 14.1, 28.1):
            self.assertEqual(type13(gains, "pilot", frequency_mhz=frequency).splitlines()[5],
                             f"{frequency:g} frequency")
        for frequency in (float("nan"), float("inf"), 0, 31):
            with self.assertRaises(ValueError):
                type13(gains, "pilot", frequency_mhz=frequency)
        gains[0, 0] = float("nan")
        with self.assertRaises(ValueError):
            type13(gains, "pilot")

    def test_wrong_angle_grid(self):
        gains = {(a, e): 0.0 for a in range(360) for e in range(91)}
        gains[360, 0] = gains.pop((0, 0))
        with self.assertRaises(ValueError):
            type13(gains, "pilot")


if __name__ == "__main__":
    unittest.main()
