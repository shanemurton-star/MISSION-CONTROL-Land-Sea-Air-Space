import unittest
from unittest.mock import patch
from pathlib import Path
from hf_azimuth_preview import azimuth_cut,prepare


class AzimuthTests(unittest.TestCase):
    def pattern(self):
        return {(a,e):a/100 for a in range(360) for e in range(91)}

    def test_orientation_and_closed_curve(self):
        for e in (10,30,60):
            values=azimuth_cut(self.pattern(),e)
            self.assertEqual(len(values),361)
            self.assertEqual(values[0],90);self.assertEqual(values[90],180)
            self.assertEqual(values[270],0);self.assertEqual(values[360],values[0])

    def test_missing_azimuth(self):
        p=self.pattern();del p[359,90]
        with self.assertRaises(ValueError):azimuth_cut(p,10)

    def test_unsupported_elevation(self):
        with self.assertRaises(ValueError):azimuth_cut(self.pattern(),15)

    def test_null_floor(self):
        p=self.pattern();p[90,10]=-999.99
        self.assertEqual(azimuth_cut(p,10)[0],-12000)

    def audit(self,change=None):
        p=self.pattern()
        def read(path,soil=False):
            if path.name in ("dipole-soil121.out","dipole61.out"):
                return {(90,e):p[90,e] for e in range(91)}
            data=p.copy()
            if change and path.name=="dipole-20m-full-soil121.out":change(data)
            return data
        with patch("hf_azimuth_preview.check_geometry"),patch("hf_azimuth_preview.read_pattern",side_effect=read):
            return prepare(Path("unused"))

    def test_full_audit(self):self.assertEqual(set(self.audit()),{"soil","pec"})

    def test_full_audit_missing_direction(self):
        with self.assertRaises(ValueError):self.audit(lambda p:p.pop((359,90)))

    def test_refinement_rejects_off_broadside_error(self):
        with self.assertRaises(ValueError):self.audit(lambda p:p.__setitem__((123,45),9))

    def test_independent_cut_rejects_difference(self):
        with self.assertRaises(ValueError):self.audit(lambda p:p.__setitem__((90,30),.93))


if __name__=="__main__":unittest.main()
