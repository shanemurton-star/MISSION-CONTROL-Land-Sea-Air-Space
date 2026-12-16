"""Audit fixed-feed 10m vertical; two successive refinement gates, display only."""
import argparse
import hashlib
import math
from pathlib import Path
import re
from hf_nec_patterns import ENGINE_COMMIT,read_pattern,convergence


def wires(n):
    q=299792458/(4*28.1e6)
    result=[(1,1,(0,0,.3,0,0,.325,.001)),(2,n,(0,0,.325,0,0,.3+q,.001))]
    for i,(x,y) in enumerate(((q,0),(-q,0),(0,q),(0,-q))):
        sx=.025 if x>0 else -.025 if x<0 else 0
        sy=.025 if y>0 else -.025 if y<0 else 0
        result.extend(((i+3,1,(0,0,.3,sx,sy,.3,.001)),
                       (i+7,(n+1)//2,(sx,sy,.3,x,y,.3,.001))))
    return result


def check_geometry(path,n):
    text=path.read_text(encoding="ascii")
    if text.count("STRUCTURE SPECIFICATION")!=1 or text.count("TOTAL SEGMENTS USED")!=1:
        raise ValueError("missing or ambiguous geometry")
    section=text.split("STRUCTURE SPECIFICATION",1)[1].split("TOTAL SEGMENTS USED",1)[0]
    rows=[line.split() for line in section.splitlines() if re.match(r"^\s*\d+\s+-?\d+\.\d+",line)]
    if len(rows)!=10: raise ValueError("expected ten fixed-feed wires")
    for row,(tag,count,coords) in zip(rows,wires(n)):
        if len(row)!=12 or int(row[8])!=count or int(row[11])!=tag:
            raise ValueError("wrong wire segmentation/tag")
        if any(not math.isfinite(float(row[i+1])) or abs(float(row[i+1])-value)>.000006 for i,value in enumerate(coords)):
            raise ValueError("wrong fixed feed or radial geometry")


def prepare(root):
    tables={}
    for ground in ("soil","pec"):
        patterns=[]
        for n in (241,481,721):
            path=root/f"vertical-10m-fixedfeed-{ground}{n}.out"
            check_geometry(path,n)
            data=read_pattern(path,soil=ground=="soil",frequency_mhz=28.1)
            if {a for a,_ in data}!={0}: raise ValueError("expected phi=0 cut")
            patterns.append(data)
        for a,b in zip(patterns,patterns[1:]):
            if convergence(a,b)>.1+1e-9: raise ValueError("fixed-feed refinement exceeds 0.10dB")
        tables[ground]=[round(max(-120,patterns[-1][0,e])*100) for e in range(91)]
    return tables


def emit(tables,root):
    lines=["/* DISPLAY ONLY / 28.1MHz fixed-feed radial vertical; not forecast input.",
           " * Base0.3m; fixed 25mm feed/junction wires; four quarter-wave radials.",
           " * Lossless 1mm-radius wire; soil dielectric13 / 0.005S/m.",
           " * Two successive refinement checks <=0.10dB, not measured calibration.",
           f" * OpenNEC {ENGINE_COMMIT} */"]
    for ground,values in tables.items():
        for n in (241,481,721):
            source=root/f"vertical-10m-fixedfeed-{ground}{n}.out"
            lines.append(f"/* {source.name} SHA256 {hashlib.sha256(source.read_bytes()).hexdigest()} */")
        lines.append(f"static const int16_t hf_preview_vertical_10m_{ground}[91] = {{")
        for start in range(0,91,13): lines.append("    "+", ".join(map(str,values[start:start+13]))+",")
        lines.append("};")
    return "\n".join(lines)+"\n"


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__); parser.add_argument("results",type=Path)
    args=parser.parse_args(); print(emit(prepare(args.results),args.results),end="")
