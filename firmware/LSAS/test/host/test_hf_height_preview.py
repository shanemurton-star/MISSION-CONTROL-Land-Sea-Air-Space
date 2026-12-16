"""Validate display-only height pilots without requiring the simulator."""
from pathlib import Path
import tempfile
import unittest
from hf_height_preview import check_geometry, prepare


class HeightTests(unittest.TestCase):
    def report(self, height, segments, ground, phi=90, gain=1):
        header = ("FINITE GROUND.  SOMMERFELD SOLUTION\nRELATIVE DIELECTRIC CONST.= 13.000\n"
                  "CONDUCTIVITY= 5.000E-03 MHOS/METER") if ground == "soil" else "PERFECT GROUND"
        return (f"STRUCTURE SPECIFICATION\n1 -5.31547 0.00000 {height:.5f} 5.31547 0.00000 {height:.5f} 0.00100 {segments} 1 {segments} 1\n"
                f"TOTAL SEGMENTS USED={segments}\nFREQUENCY=14.1 MHZ\n{header}\nRADIATION PATTERNS\n" +
                "\n".join(f"{theta:.2f} {phi:.2f} 1 1 {gain} 0 0 LINEAR 1 0 1 0" for theta in range(91)) + "\nDATA CARD\n")

    def fixture(self, root, **changes):
        for h in (5,15):
            for g in ("soil","pec"):
                for n in (61,121):
                    args=dict(height=h,segments=n,ground=g)
                    if (h,g,n)==(5,"soil",121): args.update(changes)
                    (root/f"dipole-{h}m-{g}{n}.out").write_text(self.report(**args))

    def test_complete(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp); self.fixture(root)
            tables=prepare(root)
            self.assertEqual(len(tables),4)
            self.assertTrue(all(v==[100]*91 for v in tables.values()))

    def test_wrong_height(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp); self.fixture(root,height=10)
            with self.assertRaises(ValueError): prepare(root)

    def test_wrong_segmentation(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp); self.fixture(root,segments=31)
            with self.assertRaises(ValueError): prepare(root)

    def test_wrong_cut(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp); self.fixture(root,phi=0)
            with self.assertRaises(ValueError): prepare(root)

    def test_nonconverged(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp); self.fixture(root,gain=1.11)
            with self.assertRaises(ValueError): prepare(root)

    def test_missing_geometry(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"bad.out"; path.write_text("RADIATION PATTERNS")
            with self.assertRaises(ValueError): check_geometry(path,5,121)


if __name__=="__main__": unittest.main()
