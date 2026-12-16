"""Audit fixed-height 20m dipole reports; emit DISPLAY ONLY tables to stdout."""
import argparse
import hashlib
import math
from pathlib import Path
import re
from hf_nec_patterns import ENGINE_COMMIT, read_pattern, convergence


def check_geometry(path, height, segments):
    text = path.read_text(encoding="ascii")
    if text.count("STRUCTURE SPECIFICATION") != 1 or text.count("TOTAL SEGMENTS USED") != 1:
        raise ValueError("missing or ambiguous wire geometry")
    structure = text.split("STRUCTURE SPECIFICATION", 1)[1].split("TOTAL SEGMENTS USED", 1)[0]
    rows = [line.split() for line in structure.splitlines()
            if re.match(r"^\s*\d+\s+-?\d+\.\d+", line)]
    if len(rows) != 1 or len(rows[0]) != 12:
        raise ValueError("expected exactly one dipole wire")
    row = rows[0]
    expected = (-5.31547, 0, height, 5.31547, 0, height, .001)
    if any(not math.isfinite(float(row[i+1])) or abs(float(row[i+1])-value) > .000001 for i,value in enumerate(expected)):
        raise ValueError("wrong dipole geometry")
    if int(row[8]) != segments:
        raise ValueError("wrong segmentation")


def prepare(root):
    tables = {}
    for height in (5, 15):
        for ground in ("soil", "pec"):
            paths = [root / f"dipole-{height}m-{ground}{n}.out" for n in (61,121)]
            for path,n in zip(paths,(61,121)):
                check_geometry(path,height,n)
            coarse,fine = [read_pattern(p,soil=ground=="soil") for p in paths]
            if convergence(coarse,fine) > .1:
                raise ValueError("dipole segmentation difference exceeds 0.1 dB")
            if {phi for phi,_ in fine} != {90}:
                raise ValueError("expected broadside phi=90 cut")
            tables[f"dipole_{height}m_{ground}"] = [round(max(-120,fine[90,e])*100) for e in range(91)]
    return tables


def emit(tables,root):
    lines = ["/* DISPLAY ONLY / fixed 20m dipole height pilots; not forecast inputs.",
             " * 14.1MHz / lossless 1mm radius wire / broadside cut.",
             " * Soil dielectric13, conductivity0.005S/m; null floor -120dBi.",
             f" * OpenNEC {ENGINE_COMMIT} */"]
    for name,values in tables.items():
        _,height,ground = name.split("_")
        source = root / f"dipole-{height}-{ground}121.out"
        lines.append(f"/* {source.name} SHA256 {hashlib.sha256(source.read_bytes()).hexdigest()} */")
        lines.append(f"static const int16_t hf_preview_{name}[91] = {{")
        for start in range(0,91,13):
            lines.append("    " + ", ".join(map(str,values[start:start+13])) + ",")
        lines.append("};")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results",type=Path)
    args = parser.parse_args()
    print(emit(prepare(args.results),args.results),end="")
