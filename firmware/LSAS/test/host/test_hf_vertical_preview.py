import tempfile
from pathlib import Path
import unittest
from hf_vertical_preview import wires,prepare


class VerticalTests(unittest.TestCase):
    def fixture(self,root,change=None,target=721):
        for ground in ("soil","pec"):
            for n in (241,481,721):
                rows=[f"{i} "+" ".join(f"{v:.5f}" for v in c)+f" {s} 1 {s} {tag}"
                      for i,(tag,s,c) in enumerate(wires(n),1)]
                g=("FINITE GROUND.  SOMMERFELD SOLUTION\nRELATIVE DIELECTRIC CONST.= 13.000\nCONDUCTIVITY= 5.000E-03 MHOS/METER") if ground=="soil" else "PERFECT GROUND"
                text="STRUCTURE SPECIFICATION\n"+"\n".join(rows)+f"\nTOTAL SEGMENTS USED\nFREQUENCY=28.1 MHZ\n{g}\nRADIATION PATTERNS\n"
                text+="\n".join(f"{t:.2f} 0.00 1 1 1.00 0 0 LINEAR 1 0 1 0" for t in range(91))+"\nDATA CARD\n"
                if change and ground=="soil" and n==target: text=change(text)
                (root/f"vertical-10m-fixedfeed-{ground}{n}.out").write_text(text)

    def test_valid(self):
        with tempfile.TemporaryDirectory() as temp:
            r=Path(temp);self.fixture(r);self.assertEqual(prepare(r),{"soil":[100]*91,"pec":[100]*91})

    def reject(self,change,target=721):
        with tempfile.TemporaryDirectory() as temp:
            r=Path(temp);self.fixture(r,change,target)
            with self.assertRaises(ValueError): prepare(r)

    def test_wrong_feed(self): self.reject(lambda t:t.replace("0.32500","0.35000"))
    def test_nonfinite_geometry(self): self.reject(lambda t:t.replace("0.32500","nan"))
    def test_wrong_frequency(self): self.reject(lambda t:t.replace("28.1 MHZ","14.1 MHZ"))
    def test_legacy_frequency_rejected(self): self.reject(lambda t:t.replace("28.1 MHZ","28.2 MHZ"))
    def test_wrong_cut(self): self.reject(lambda t:t.replace("0.00 1 1 1.00","90.00 1 1 1.00"))
    def test_wrong_ground(self): self.reject(lambda t:t.replace("13.000","4.000"))
    def test_first_refinement_rejected(self): self.reject(lambda t:t.replace("1 1 1.00","1 1 1.11"),241)
    def test_last_refinement_rejected(self): self.reject(lambda t:t.replace("1 1 1.00","1 1 1.11"))


if __name__=="__main__": unittest.main()
