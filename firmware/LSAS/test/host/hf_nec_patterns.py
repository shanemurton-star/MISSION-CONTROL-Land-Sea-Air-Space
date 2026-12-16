"""Offline NEC pilot audit/export. Not a live service or physical preset installer."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re

ENGINE_COMMIT = "b85a6aabf8c1e2ec57d5f63d7e2128c6ec315599"


def read_pattern(path, soil=False, frequency_mhz=14.1):
    text = path.read_text(encoding="ascii")
    frequencies = re.findall(r"FREQUENCY=\s*([\d.E+\-]+)\s+MHZ", text)
    if len(frequencies) != 1 or float(frequencies[0]) != frequency_mhz:
        raise ValueError("pilot requires exactly the declared single frequency")
    ground = ("FINITE GROUND.  SOMMERFELD SOLUTION" in text and
              "RELATIVE DIELECTRIC CONST.= 13.000" in text and
              "CONDUCTIVITY= 5.000E-03 MHOS/METER" in text) if soil else "PERFECT GROUND" in text
    if not ground or text.count("RADIATION PATTERNS") != 1:
        raise ValueError("pilot requires declared ground and one radiation table")
    table = text.split("RADIATION PATTERNS", 1)[1].split("DATA CARD", 1)[0]
    gains = {}
    for line in table.splitlines():
        fields = line.split()
        # Deep nulls leave the polarization-sense column blank (11 fields).
        if len(fields) not in (11, 12) or not re.match(r"^\s*\d+\.\d+\s+\d+\.\d+", line):
            continue
        theta, phi = map(float, fields[:2])
        gain = float(fields[4])
        if (not all(map(math.isfinite, (theta, phi, gain))) or
                theta != int(theta) or phi != int(phi) or
                not 0 <= theta <= 90 or not 0 <= phi < 360):
            raise ValueError("invalid angle/gain")
        key = (int(phi), 90 - int(theta))
        if key in gains:
            raise ValueError("duplicate radiation sample")
        gains[key] = gain
    phis = {phi for phi, _ in gains}
    if not phis or set(gains) != {(phi, e) for phi in phis for e in range(91)}:
        raise ValueError("incomplete elevation cut")
    return gains


def convergence(coarse, fine):
    if set(coarse) != set(fine):
        raise ValueError("different angle grids")
    # Deep nulls are excluded from dB convergence, not altered in exports.
    differences = [abs(coarse[k] - fine[k]) for k in fine
                   if min(coarse[k], fine[k]) > -100]
    if not differences:
        raise ValueError("no non-null samples")
    return max(differences)


def type13(gains, name, broadside_phi=0, omni=False, frequency_mhz=14.1):
    if not math.isfinite(frequency_mhz) or not 1.6 <= frequency_mhz <= 30:
        raise ValueError("invalid declared HF frequency")
    if any(not math.isfinite(value) for value in gains.values()):
        raise ValueError("nonfinite gain")
    if omni:
        if {phi for phi, _ in gains} != {0}:
            raise ValueError("omni pilot requires phi=0 cut")
    elif set(gains) != {(a, e) for a in range(360) for e in range(91)}:
        raise ValueError("directional export requires full hemisphere")
    lines = [name, "4 parameters", "0 max gain", "13 antenna type",
             "0 efficiency", f"{frequency_mhz:g} frequency"]
    for azimuth in range(360):
        phi = 0 if omni else (azimuth + broadside_phi) % 360
        values = [gains[phi, e] for e in range(91)]
        lines.append(str(azimuth) + " " + " ".join(f"{v:.3f}" for v in values[:10]))
        for start in range(10, 90, 10):
            lines.append(" ".join(f"{v:.3f}" for v in values[start:start + 10]))
        lines.append(f"{values[90]:.3f}")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path)
    parser.add_argument("--export", type=Path, help="new directory only, never SD")
    args = parser.parse_args()
    parsed = {name: read_pattern(args.results / f"{name}.out") for name in
              ("dipole31", "dipole61", "vertical31", "vertical61", "dipole-full")}
    report = {name: convergence(parsed[name + "31"], parsed[name + "61"])
              for name in ("dipole", "vertical")}
    if max(report.values()) > .1:
        raise ValueError(f"segmentation convergence exceeds 0.1 dB: {report}")
    cut = {(90, e): parsed["dipole-full"][90, e] for e in range(91)}
    if convergence(cut, parsed["dipole61"]) != 0:
        raise ValueError("full-grid broadside differs from cut")
    for name in ("dipole61", "vertical61"):
        peak = max(parsed[name], key=parsed[name].get)
        report[name + "_peak"] = {"elevation": peak[1], "gain_dbi": parsed[name][peak]}
    if args.export:
        args.export.mkdir()  # no overwrite, no implicit parents or SD install
        assets = {
            "dipole-20m-10m-pec.t13": type13(parsed["dipole-full"],
                "MODEL PILOT / Half-wave dipole 10m / PEC / broadside=0", 90),
            "vertical-20m-pec.t13": type13(parsed["vertical61"],
                "MODEL PILOT / Ground-mounted quarter-wave vertical / PEC", omni=True),
        }
        hashes = {}
        for name, content in assets.items():
            with (args.export / name).open("x", encoding="ascii") as output:
                output.write(content)
            hashes[name] = hashlib.sha256(content.encode("ascii")).hexdigest()
        manifest = dict(engine="OpenNEC", engine_commit=ENGINE_COMMIT,
                        frequency_mhz=14.1, assumptions="lossless wire, 1mm radius, perfect ground; no feedline/mismatch loss",
                        pilot_only=True, report=report, sha256=hashes)
        with (args.export / "manifest.json").open("x") as output:
            json.dump(manifest, output, indent=2)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
