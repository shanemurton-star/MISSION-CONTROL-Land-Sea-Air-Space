"""Audit 40m/10m NEC pilots and emit display-only elevation tables."""
import argparse
import hashlib
import math
from pathlib import Path
import re
from hf_nec_patterns import ENGINE_COMMIT, read_pattern, convergence

BANDS = ((40,7.1),(10,28.1))


def expected_wires(frequency, antenna, height, segments):
    q=299792458/(4*frequency*1e6)
    if antenna=="dipole":
        return [(1,segments,(-q,0,height,q,0,height,.001))]
    radial_segments=(segments+1)//2
    return [(1,segments,(0,0,.3,0,0,.3+q,.001))] + [
        (tag,radial_segments,(0,0,.3,x,y,.3,.001))
        for tag,(x,y) in enumerate(((q,0),(-q,0),(0,q),(0,-q)),2)]


def check_geometry(path, frequency, antenna, height, segments):
    text=path.read_text(encoding="ascii")
    if text.count("STRUCTURE SPECIFICATION")!=1 or text.count("TOTAL SEGMENTS USED")!=1:
        raise ValueError("missing or ambiguous geometry")
    structure=text.split("STRUCTURE SPECIFICATION",1)[1].split("TOTAL SEGMENTS USED",1)[0]
    rows=[line.split() for line in structure.splitlines()
          if re.match(r"^\s*\d+\s+-?\d+\.\d+",line)]
    expected=expected_wires(frequency,antenna,height,segments)
    if len(rows)!=len(expected): raise ValueError("wrong wire count")
    for row,(tag,n,coords) in zip(rows,expected):
        if len(row)!=12 or int(row[8])!=n or int(row[11])!=tag:
            raise ValueError("wrong wire segmentation/tag")
        if any(not math.isfinite(float(row[i+1])) or abs(float(row[i+1])-value)>.000006 for i,value in enumerate(coords)):
            raise ValueError("wrong wire geometry")


def prepare(root):
    tables={}
    for band,frequency in BANDS:
        for antenna in ("dipole","vertical"):
            # Refined 10m radial vertical did not converge (0.12dB); no fallback.
            if band==10 and antenna=="vertical": continue
            for height in ((5,10,15) if antenna=="dipole" else (.3,)):
                for ground in ("soil","pec"):
                    stem=f"{antenna}-{band}m-{height}m-{ground}"
                    counts=(121,241) if band==10 and antenna=="vertical" else (61,121)
                    paths=[root/f"{stem}{n}.out" for n in counts]
                    for path,n in zip(paths,counts):
                        check_geometry(path,frequency,antenna,height,n)
                    coarse,fine=[read_pattern(p,soil=ground=="soil",frequency_mhz=frequency) for p in paths]
                    delta=convergence(coarse,fine)
                    # Reports print hundredths; ignore binary-float roundoff at 0.10.
                    if delta>.1+1e-9: raise ValueError(f"{stem}: segmentation delta {delta}")
                    phi=90 if antenna=="dipole" else 0
                    if {a for a,_ in fine}!={phi}: raise ValueError("wrong elevation cut")
                    tables[stem]=[round(max(-120,fine[phi,e])*100) for e in range(91)]
    return tables


def symbol(stem):
    return "hf_band_"+stem.replace("-","_").replace(".","p")


def emit(tables,root):
    lines=["/* DISPLAY ONLY: independent 40m/10m simulations, not forecast inputs.",
           " * 40m 7.1MHz / 10m 28.1MHz; no frequency substitution.",
           " * Lossless 1mm-radius wire. Soil dielectric13 / 0.005S/m.",
           " * Fixed-height broadside dipoles; vertical base0.3m, four radials.",
           " * No feedline/mismatch loss; deep-null display floor -120dBi.",
           f" * OpenNEC {ENGINE_COMMIT} */"]
    for stem,values in tables.items():
        fine=241 if stem.startswith("vertical-10m-") else 121
        source=root/f"{stem}{fine}.out"
        lines.append(f"/* {source.name} SHA256 {hashlib.sha256(source.read_bytes()).hexdigest()} */")
        lines.append(f"static const int16_t {symbol(stem)}[91] = {{")
        for start in range(0,91,13):
            lines.append("    "+", ".join(map(str,values[start:start+13]))+",")
        lines.append("};")
    return "\n".join(lines)+"\n"


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results",type=Path)
    args=parser.parse_args()
    print(emit(prepare(args.results),args.results),end="")
