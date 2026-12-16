"""Audit a full 20m/10m-high dipole hemisphere; emit display-only azimuth cuts."""
import argparse
import hashlib
from pathlib import Path
from hf_band_preview import check_geometry
from hf_nec_patterns import ENGINE_COMMIT, read_pattern, convergence, type13

ELEVATIONS=(10,30,60)


def azimuth_cut(pattern,elevation):
    if elevation not in ELEVATIONS or set(pattern)!={(a,e) for a in range(360) for e in range(91)}:
        raise ValueError("full hemisphere and supported elevation required")
    # NEC wire lies on x axis; relative zero is broadside phi=90, NOT station north.
    result=[round(max(-120,pattern[(a+90)%360,elevation])*100) for a in range(360)]
    return result+[result[0]]


def prepare(root):
    patterns={}
    for ground in ("soil","pec"):
        samples=[]
        for n in (61,121):
            path=root/f"dipole-20m-full-{ground}{n}.out"
            check_geometry(path,14.1,"dipole",10,n)
            data=read_pattern(path,soil=ground=="soil")
            if set(data)!={(a,e) for a in range(360) for e in range(91)}:
                raise ValueError("missing full hemisphere")
            samples.append(data)
        if convergence(*samples)>.1+1e-9:
            raise ValueError("full hemisphere refinement exceeds 0.10dB")
        reference=read_pattern(root/("dipole-soil121.out" if ground=="soil" else "dipole61.out"),soil=ground=="soil")
        compared=samples[1] if ground=="soil" else samples[0]
        cut={(90,e):compared[90,e] for e in range(91)}
        if convergence(reference,cut)>.01+1e-9:
            raise ValueError("full grid differs from independent broadside cut")
        patterns[ground]=samples[1]
    return patterns


def emit(patterns,root):
    lines=["/* DISPLAY ONLY / 14.1MHz half-wave dipole, 10m high, lossless 1mm wire.",
           " * Azimuth zero = broadside, NOT geographic north. Soil eps13 / 0.005S/m.",
           " * Full hemisphere refinement <=0.10dB; no saved-antenna mapping.",
           f" * OpenNEC {ENGINE_COMMIT} */"]
    for g,p in patterns.items():
        for n in (61,121):
            source=root/f"dipole-20m-full-{g}{n}.out"
            lines.append(f"/* {source.name} SHA256 {hashlib.sha256(source.read_bytes()).hexdigest()} */")
        lines.append(f"static const int16_t hf_azimuth_{g}[3][361] = {{")
        for e in ELEVATIONS:
            values=azimuth_cut(p,e);lines.append(f"    {{ /* {e} degree elevation */")
            for start in range(0,361,19): lines.append("        "+", ".join(map(str,values[start:start+19]))+",")
            lines.append("    },")
        lines.append("};")
    return "\n".join(lines)+"\n"


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("results",type=Path)
    parser.add_argument("--export",type=Path,help="new offline Type13 directory only, never SD")
    args=parser.parse_args();patterns=prepare(args.results)
    if args.export:
        args.export.mkdir()
        for g,p in patterns.items():
            with (args.export/f"dipole-20m-10m-{g}.t13").open("x",encoding="ascii") as output:
                output.write(type13(p,f"PILOT / 20m dipole 10m / {g} / broadside=0",90))
    print(emit(patterns,args.results),end="")
