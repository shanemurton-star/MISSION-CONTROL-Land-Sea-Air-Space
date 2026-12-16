#!/usr/bin/env python3
"""Compile the isolated HF port using the panel's actual compile flags.

No firmware linking/flashing. Requires an existing ESP-IDF build directory.
Uses a fresh temporary directory and reports individual compiler stack frames,
not measured task-stack requirements or P4 execution time.
"""
import argparse
import json
from pathlib import Path
import shlex
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--optimization", choices=("Og", "O2"), default="O2")
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    entries = json.loads((project / "build/compile_commands.json").read_text())
    entry = next(e for e in entries if Path(e["file"]).name == "hf_antenna.c")
    original = shlex.split(entry["command"])
    flags = []
    i = 1
    while i < len(original):
        token = original[i]
        if token == "-o":
            i += 2
            continue
        if token == "-c":
            i += 1
            continue
        if token == entry["file"]:
            i += 1
            continue
        flags.append(token)
        i += 1
    # Preserve ABI/architecture/SDK flags. Upstream warnings remain visible,
    # but are not errors in this isolated feasibility build.
    flags += ["-Wno-error", "-" + args.optimization, "-fstack-usage",
              "-I" + str(project / "test/itu_port"), "-I" + str(project / "main")]
    output = Path(tempfile.mkdtemp(prefix="mc-hf-p4-"))
    compiler = Path(original[0])
    prefix = str(compiler).removesuffix("gcc")
    sources = sorted((project / "test/itu_port").glob("*.c"))
    sources += [project / "main" / name for name in
                ("hf_ionosphere.c", "hf_noise_data.c", "hf_variability.c", "hf_antenna.c",
                 "hf_directional_antenna.c", "hf_directional_query.c")]
    objects = []
    print(f"Isolated output: {output}", flush=True)
    for source in sources:
        obj = output / (source.stem + ".o")
        subprocess.run([str(compiler), *flags, "-c", str(source), "-o", str(obj)],
                       cwd=entry["directory"], check=True)
        objects.append(obj)
    combined = output / "hf_port_combined.o"
    subprocess.run([str(compiler), "-nostdlib", "-r", *map(str, objects), "-o", str(combined)], check=True)
    print("\nCombined relocatable object (not a linked firmware image):", flush=True)
    subprocess.run([prefix + "size", str(combined)], check=True)
    print("\nRemaining external references:", flush=True)
    external = subprocess.check_output([prefix + "nm", "-u", str(combined)], text=True)
    print(external, end="", flush=True)
    imported = {line.split()[-1] for line in external.splitlines() if line.split()}
    forbidden = imported & {"malloc", "calloc", "realloc", "free", "dlopen", "dlsym", "exit", "abort"}
    if forbidden:
        raise RuntimeError(f"Desktop/allocating dependencies found: {sorted(forbidden)}")
    frames = []
    for file in output.glob("*.su"):
        for line in file.read_text().splitlines():
            columns = line.split("\t")
            if len(columns) == 3:
                frames.append((int(columns[1]), columns[0], columns[2]))
    print("\nLargest individual target stack frames (not whole call chains):")
    for size, function, kind in sorted(frames, reverse=True)[:15]:
        print(f"{size:7d} bytes {kind:16s} {function}")
    if not frames or any(kind != "static" or size > 16384 for size, _, kind in frames):
        raise RuntimeError("Missing stack report, dynamic frame, or individual frame above 16 KiB")
    probe = output / "sizes.o"
    subprocess.run([str(compiler), *flags, "-c", str(project / "test/host/hf_p4_sizes.c"),
                    "-o", str(probe)], cwd=entry["directory"], check=True)
    print("\nTarget ABI storage blocks (antenna block needed twice):", flush=True)
    symbols = subprocess.check_output([prefix + "nm", "-S", "--radix=d", str(probe)], text=True)
    for line in symbols.splitlines():
        if "hf_size_" in line:
            columns = line.split()
            print(f"{int(columns[1]):7d} bytes {columns[-1]}")
    print("No active build configuration, firmware image or panel changed.")


if __name__ == "__main__":
    main()
