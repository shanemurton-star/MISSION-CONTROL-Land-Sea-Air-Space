import tempfile
from pathlib import Path
from deploy_logbook_recovery import deploy


with tempfile.TemporaryDirectory() as temporary:
    root = Path(temporary)
    archive, card = root / "archive", root / "card"
    for p in (archive / "staged/logbook/backup", archive / "original-logbook", card / "logbook"):
        p.mkdir(parents=True)
    for p in (archive / "original-logbook", card / "logbook"):
        (p / "qsos.bin").write_bytes(b"original")
        (p / "stats.dat").write_bytes(b"old stats")
    (archive / "staged/logbook/qsos.bin").write_bytes(b"corrected")
    (card / "logbook/qsos.bin").write_bytes(b"unexpected change")
    try:
        deploy(archive, card)
        raise AssertionError("Changed original must be refused")
    except ValueError:
        pass
    assert (card / "logbook/qsos.bin").read_bytes() == b"unexpected change"
    assert not (card / "logbook-before-time-recovery").exists()
    (card / "logbook/qsos.bin").write_bytes(b"original")
    (card / "logbook-time-recovery-staged").mkdir()
    (card / "logbook-time-recovery-staged/qsos.bin").write_bytes(b"incomplete")
    try:
        deploy(archive, card)
        raise AssertionError("Mismatched staging copy must be refused")
    except ValueError:
        pass
    assert (card / "logbook/qsos.bin").read_bytes() == b"original"
    (card / "logbook-time-recovery-staged/qsos.bin").write_bytes(b"corrected")
    (card / "logbook-time-recovery-staged/._qsos.bin").write_bytes(b"AppleDouble metadata")
    deploy(archive, card)
    assert (card / "logbook/qsos.bin").read_bytes() == b"corrected"
    assert not (card / "logbook/stats.dat").exists()
    assert (card / "logbook-before-time-recovery/qsos.bin").read_bytes() == b"original"
    assert (card / "logbook-before-time-recovery/stats.dat").read_bytes() == b"old stats"
    try:
        deploy(archive, card)
        raise AssertionError("Existing backup must be refused")
    except ValueError:
        pass
print("Recovery deployment safety tests passed")
