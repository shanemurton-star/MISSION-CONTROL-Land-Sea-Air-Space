import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from hf_multiband_audit import audit


class AuditTests(unittest.TestCase):
    def test_all_exact_bands_and_grounds(self):
        self.run_audit()

    def run_audit(self, fault=None):
        full = {(a, e): 1.0 for a in range(360) for e in range(91)}
        with tempfile.TemporaryDirectory() as root:
            path = Path(root)
            for band in ("40m", "10m"):
                for ground in ("soil", "pec"):
                    for segments in (61, 121):
                        (path / f"dipole-{band}-full-{ground}{segments}.out").write_text("provenance")
            def read(file, soil, frequency):
                self.assertEqual(frequency, 7.1 if "40m" in file.name else 28.1)
                self.assertEqual(soil, "soil" in file.name)
                if "full" not in file.name:
                    return {(90, e): 2.0 if fault == "cut" else 1.0 for e in range(91)}
                result = dict(full)
                if fault == "convergence" and "121" in file.name:
                    result[0, 0] = 1.2
                return result
            with patch("hf_multiband_audit.read_pattern", side_effect=read):
                if fault:
                    with self.assertRaises(ValueError):
                        audit(path, path)
                else:
                    report, assets, oracles = audit(path, path)
                    self.assertEqual(len(report), 4)
                    for name in assets:
                        self.assertEqual(report[name]["full_hemisphere_samples"], 32760)
                        self.assertEqual(report[name]["bytes"], len(assets[name].encode("ascii")))
                        self.assertEqual(len(oracles[name]), 32760 * 8)

    def test_rejects_convergence_failure(self):
        self.run_audit("convergence")

    def test_rejects_independent_cut_difference(self):
        self.run_audit("cut")


if __name__ == "__main__":
    unittest.main()
