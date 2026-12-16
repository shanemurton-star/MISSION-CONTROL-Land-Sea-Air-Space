#!/usr/bin/env python3
"""Stage/verify fixed HF coefficient files for later SD provisioning.

Never writes a connected card, overwrites a bundle, or downloads data.
Hashes detect corruption, not authenticity; source provenance must be checked
against the pinned checkout before staging. No antenna assets are included.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

PIN = "82017594a1c6cacfaa7e86954c4ae7b3a5825a3d"
NAMES = tuple(name for month in range(1, 13)
              for name in (f"ionos{month:02d}.bin", f"COEFF{month:02d}W.txt")) + ("P1239-3 Decile Factors.txt",)


def digest(path):
    hasher = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(65536), b""):
            hasher.update(block)
    return hasher.hexdigest()


def regular_file(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"Missing/nonregular asset: {path}")


def stage(source, output):
    # Preflight exact filenames before creating anything. Existing output is
    # never overwritten, even if incomplete. Caller may preserve/review it.
    for name in NAMES:
        regular_file(source / name)
    output.mkdir(parents=True, exist_ok=False)
    files = []
    for name in NAMES:
        src, dst = source / name, output / name
        expected = digest(src)
        shutil.copyfile(src, dst)
        if digest(dst) != expected or digest(src) != expected:
            raise ValueError(f"Asset changed during copy: {name}")
        files.append({"name": name, "bytes": dst.stat().st_size, "sha256": expected})
    manifest = {"schema": 1, "source_commit": PIN, "files": files,
                "scope": "Monthly coefficients only; no antenna/mode/SSN policy"}
    with (output / "manifest.json").open("x") as stream:
        json.dump(manifest, stream, indent=2)
        stream.write("\n")
    return verify(output)


def verify(bundle):
    regular_file(bundle / "manifest.json")
    if (bundle / "manifest.json").stat().st_size > 16384:
        raise ValueError("Oversized manifest")
    manifest = json.loads((bundle / "manifest.json").read_text())
    if manifest.get("schema") != 1 or manifest.get("source_commit") != PIN:
        raise ValueError("Unsupported bundle schema/provenance")
    entries = manifest.get("files")
    if not isinstance(entries, list) or len(entries) != len(NAMES) or not all(isinstance(entry, dict) for entry in entries):
        raise ValueError("Incomplete manifest")
    # Fixed allowlist/order rejects duplicates and traversal paths.
    if [entry.get("name") for entry in entries] != list(NAMES):
        raise ValueError("Unexpected asset names/order")
    total = 0
    for entry in entries:
        path = bundle / entry["name"]
        regular_file(path)
        if path.stat().st_size != entry.get("bytes") or digest(path) != entry.get("sha256"):
            raise ValueError(f"Corrupt asset: {path.name}")
        total += path.stat().st_size
    return total


def catalog(bundle):
    verify(bundle)
    entries = json.loads((bundle / "manifest.json").read_text())["files"]
    lines = ["/* Generated from verified pinned coefficients; see HF_REQUEST.md. */",
             "static const hf_asset_descriptor_t hf_asset_catalog[] = {"]
    for entry in entries:
        digest_bytes = ",".join("0x" + entry["sha256"][i:i+2] for i in range(0, 64, 2))
        lines.append(f'    {{"{entry["name"]}", {entry["bytes"]}U, {{{digest_bytes}}}}},')
    lines.append("};")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    create = sub.add_parser("stage")
    create.add_argument("source", type=Path)
    create.add_argument("output", type=Path)
    check = sub.add_parser("verify")
    check.add_argument("bundle", type=Path)
    generated = sub.add_parser("catalog")
    generated.add_argument("bundle", type=Path)
    args = parser.parse_args()
    if args.command == "catalog":
        print(catalog(args.bundle), end="")
    else:
        total = stage(args.source, args.output) if args.command == "stage" else verify(args.bundle)
        print(f"HF bundle verified: {len(NAMES)} assets, {total:,} bytes ({total / 1048576:.2f} MiB).")
