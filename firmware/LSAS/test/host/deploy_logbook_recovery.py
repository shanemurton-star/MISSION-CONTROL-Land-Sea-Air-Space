#!/usr/bin/env python3
"""Install a pre-verified offline rebuild, preserving the original SD directory.

No QRZ network access, NVS changes, or deletion. Refuses an existing backup
and verifies every copied file before moving the original directory. An exact
staging copy can be resumed. macOS AppleDouble metadata is not firmware data.
Run with the panel powered off and the SD mounted on the Mac.
"""
import argparse
import hashlib
from pathlib import Path
import shutil


def inventory(root):
    return {
        str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
        for path in root.rglob("*") if path.is_file() and not path.name.startswith("._")
    }


def deploy(archive, missioncontrol):
    original = missioncontrol / "logbook"
    staged = archive / "staged/logbook"
    mac_backup = archive / "original-logbook"
    sd_staging = missioncontrol / "logbook-time-recovery-staged"
    sd_backup = missioncontrol / "logbook-before-time-recovery"
    if any(p.is_symlink() for p in (original, staged, mac_backup, missioncontrol)):
        raise ValueError("Symlink targets are not supported")
    if not (staged / "qsos.bin").is_file() or (staged / "stats.dat").exists():
        raise ValueError("Expected rebuilt database with no stale statistics cache")
    if sd_staging.is_symlink() or sd_backup.exists():
        raise ValueError("Staging symlink/backup already exists; inspect before retrying")
    before = inventory(original)
    if not before or before != inventory(mac_backup):
        raise ValueError("Original SD does not match verified Mac backup")
    expected = inventory(staged)
    if not sd_staging.exists():
        shutil.copytree(staged, sd_staging, copy_function=shutil.copyfile)
    if inventory(sd_staging) != expected:
        raise ValueError("SD staging copy failed verification; original is unchanged")
    if inventory(original) != before:
        raise ValueError("Original changed during copy; refusing replacement")
    original.rename(sd_backup)
    try:
        sd_staging.rename(original)
    except OSError:
        sd_backup.rename(original)
        raise
    if inventory(original) != expected or inventory(sd_backup) != before:
        raise ValueError("Post-install verification failed; preserve card for inspection")
    print("Installed verified rebuilt logbook. Original retained at:", sd_backup)
    print("Mac backup:", mac_backup)
    print("Statistics will rebuild locally when the panel opens Logbook/Contact Lookup.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("missioncontrol", type=Path)
    parser.add_argument("--apply", action="store_true", required=True)
    args = parser.parse_args()
    deploy(args.archive.resolve(), args.missioncontrol.resolve())
