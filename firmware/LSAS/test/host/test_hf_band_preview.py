import tempfile
from pathlib import Path
import unittest
from hf_band_preview import BANDS,expected_wires,prepare


class BandTests(unittest.TestCase):
    def fixture(self,root,change=None):
        for band,f in BANDS:
            for a in ("dipole","vertical"):
                for h in ((5,10,15) if a=="dipole" else (.3,)):
                    for g in ("soil","pec"):
                        for n in (61,121):
                            wires=expected_wires(f,a,h,n)
                            rows=[f"{i} "+" ".join(f"{v:.5f}" for v in c)+f" {s} 1 {s} {tag}"
                                  for i,(tag,s,c) in enumerate(wires,1)]
                            ground=("FINITE GROUND.  SOMMERFELD SOLUTION\nRELATIVE DIELECTRIC CONST.= 13.000\nCONDUCTIVITY= 5.000E-03 MHOS/METER") if g=="soil" else "PERFECT GROUND"
                            phi=90 if a=="dipole" else 0
                            text="STRUCTURE SPECIFICATION\n"+"\n".join(rows)+f"\nTOTAL SEGMENTS USED\nFREQUENCY={f} MHZ\n{ground}\nRADIATION PATTERNS\n"
                            text+="\n".join(f"{t:.2f} {phi:.2f} 1 1 1.00 0 0 LINEAR 1 0 1 0" for t in range(91))+"\nDATA CARD\n"
                            if change and (band,a,h,g,n)==(40,"dipole",5,"soil",121): text=change(text)
                            (root/f"{a}-{band}m-{h}m-{g}{n}.out").write_text(text)

    def test_valid_and_exclusion(self):
        with tempfile.TemporaryDirectory() as temp:
            r=Path(temp); self.fixture(r); tables=prepare(r)
            self.assertEqual(len(tables),14)
            self.assertTrue(all(v==[100]*91 for v in tables.values()))
            self.assertFalse(any(k.startswith("vertical-10m") for k in tables))

    def rejected(self,change):
        with tempfile.TemporaryDirectory() as temp:
            r=Path(temp); self.fixture(r,change)
            with self.assertRaises(ValueError): prepare(r)

    def test_wrong_frequency(self): self.rejected(lambda t:t.replace("FREQUENCY=7.1","FREQUENCY=14.1"))
    def test_wrong_geometry(self): self.rejected(lambda t:t.replace("5.00000","10.00000"))
    def test_wrong_cut(self): self.rejected(lambda t:t.replace("90.00 1 1","0.00 1 1"))
    def test_nonconverged(self): self.rejected(lambda t:t.replace("1 1 1.00","1 1 1.11"))
    def test_wrong_ground(self): self.rejected(lambda t:t.replace("13.000","4.000"))

    def test_legacy_10m_frequency_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            r=Path(temp); self.fixture(r)
            path=r/"dipole-10m-5m-soil121.out"
            path.write_text(path.read_text().replace("FREQUENCY=28.1","FREQUENCY=28.2"))
            with self.assertRaises(ValueError): prepare(r)


if __name__=="__main__": unittest.main()
