"""Audit exact 40m/10m full hemispheres. Export only after all models pass."""
import argparse
import hashlib
import json
import struct
from pathlib import Path
from hf_nec_patterns import ENGINE_COMMIT, read_pattern, convergence, type13


def audit(results, cuts):
    report, assets, oracles = {}, {}, {}
    for band, frequency in (("40m", 7.1), ("10m", 28.1)):
        for ground in ("soil", "pec"):
            stem = f"dipole-{band}-full-{ground}"
            coarse = read_pattern(results / f"{stem}61.out", ground == "soil", frequency)
            fine = read_pattern(results / f"{stem}121.out", ground == "soil", frequency)
            delta = convergence(coarse, fine)
            if delta > .1:
                raise ValueError(f"{stem}: full-hemisphere convergence {delta:g} dB exceeds 0.1")
            independent = read_pattern(cuts / f"dipole-{band}-10m-{ground}121.out", ground == "soil", frequency)
            cut = {(90, e): fine[90, e] for e in range(91)}
            if convergence(cut, independent) != 0:
                raise ValueError(f"{stem}: independent broadside cut differs")
            name = f"dipole-{band}-10m-{ground}.t13"
            content = type13(fine, f"MODEL AUDIT / {band} dipole 10m / {ground} / broadside=0",
                             broadside_phi=90, frequency_mhz=frequency)
            assets[name] = content
            oracles[name] = struct.pack("<32760d", *(fine[(a + 90) % 360, e]
                                                    for a in range(360) for e in range(91)))
            report[name] = dict(frequency_mhz=frequency, height_m=10,
                                full_hemisphere_samples=len(fine), convergence_db=delta,
                                broadside_delta_db=0, bytes=len(content.encode("ascii")),
                                sha256=hashlib.sha256(content.encode("ascii")).hexdigest(),
                                coarse_report_sha256=hashlib.sha256((results / f"{stem}61.out").read_bytes()).hexdigest(),
                                fine_report_sha256=hashlib.sha256((results / f"{stem}121.out").read_bytes()).hexdigest())
    return report, assets, oracles


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path)
    parser.add_argument("cuts", type=Path)
    parser.add_argument("--export", type=Path, help="New directory only; never installs to SD")
    args = parser.parse_args()
    report, assets, oracles = audit(args.results, args.cuts)
    manifest = dict(engine="OpenNEC", engine_commit=ENGINE_COMMIT,
                    assumptions="Lossless 1mm wire, tuned half-wave dipole at 10m; soil epsilon13/0.005S/m or PEC; no feedline/mismatch loss",
                    forecast_enabled=False, reader_and_circuit_validation_pending=True, models=report)
    if args.export:
        args.export.mkdir()
        for name, content in assets.items():
            with (args.export / name).open("x", encoding="ascii") as output:
                output.write(content)
            with (args.export / (name + ".oracle")).open("xb") as output:
                output.write(oracles[name])
        with (args.export / "manifest.json").open("x") as output:
            json.dump(manifest, output, indent=2)
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
