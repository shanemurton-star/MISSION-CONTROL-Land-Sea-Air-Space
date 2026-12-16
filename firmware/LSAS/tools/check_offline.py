#!/usr/bin/env python3
"""Run existing bounded model regressions without network or serial access."""
from pathlib import Path
import ast
import datetime
import os
import subprocess

root = Path(__file__).resolve().parents[1]
# Reuse the existing suite's case inventory without executing its historical runner
# (that runner writes into an archived evidence directory).
tree = ast.parse((root / "test/host/run_health_map_checks.py").read_text())
cases = next(ast.literal_eval(node.value) for node in tree.body
             if isinstance(node, ast.Assign)
             and any(isinstance(t, ast.Name) and t.id == "cases" for t in node.targets))
stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
out = root / "build" / "offline-checks" / stamp
out.mkdir(parents=True)
env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")
with (out / "checks.log").open("w") as log:
    for name, files in cases.items():
        exe = out / name
        subprocess.run(["cc", "-std=c11", "-g", "-fsanitize=address,undefined",
                        "-fno-omit-frame-pointer", "-I", str(root / "main"),
                        "-I", str(root / "test/host"), *files, "-lm", "-lpthread",
                        "-o", str(exe)], cwd=root, env=env, check=True,
                       stdout=log, stderr=log)
        subprocess.run([str(exe)], cwd=root, env=env, check=True,
                       stdout=log, stderr=log)
print(f"PASS: {len(cases)} existing ASan/UBSan model groups. Log: {out / 'checks.log'}")
