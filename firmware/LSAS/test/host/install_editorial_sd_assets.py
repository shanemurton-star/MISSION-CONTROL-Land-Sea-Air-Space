"""Merge only the two editorial asset folders; verify all protected SD data."""
from pathlib import Path
import argparse, hashlib, json, os, shutil, tempfile, time

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / 'build/editorial-recovery'
REPORT = BUILD / 'asset-upgrade'


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--card', type=Path, default=Path('/Volumes/ESP32'))
    parser.add_argument('--install', action='store_true')
    args = parser.parse_args()
    card = args.card.resolve()
    assert card == Path('/Volumes/ESP32') and os.path.ismount(card)
    device = card.stat().st_dev
    root = card / 'missioncontrol'
    assert (root / 'logbook').is_dir() and (root / 'maps').is_dir()
    before = json.loads((REPORT / 'sd-protected-before.json').read_text())
    assert Path(before['root']) == root
    sources = []
    art = BUILD / 'sd/missioncontrol/art/editorial-v2'
    for p in sorted(art.iterdir()):
        if p.suffix == '.mca' or p.name == 'manifest.json':
            sources.append((p, Path('art/editorial-v2') / p.name))
    maps = BUILD / 'map-pack/sd/missioncontrol/maps/sharp-editorial-v1'
    for p in sorted(maps.rglob('*')):
        if p.is_file():
            sources.append((p, Path('maps/sharp-editorial-v1') / p.relative_to(maps)))
    assert len(sources) == 907
    sources.sort(key=lambda row: (row[0].name == 'manifest.json', str(row[1])))
    records = []
    for src, rel in sources:
        assert not src.is_symlink() and '..' not in rel.parts
        dst = root / rel
        assert dst.resolve().is_relative_to(root)
        records.append({'path':str(rel), 'bytes':src.stat().st_size, 'sha256':sha(src)})
    total = sum(x['bytes'] for x in records)
    assert shutil.disk_usage(card).free > total + 2 * 1024 * 1024
    (REPORT / 'sd-install-plan.json').write_text(json.dumps({'card':str(card), 'files':records}, indent=2)+'\n')
    print(f'Prepared {len(sources)} asset files / {total:,} bytes. No logbook, history, credential or cache directory is selected.', flush=True)
    if not args.install:
        return
    backup = REPORT / ('sd-asset-backup-' + time.strftime('%Y%m%d-%H%M%S'))
    copied = skipped = backups = 0
    for i, ((src, rel), record) in enumerate(zip(sources, records)):
        assert os.path.ismount(card) and card.stat().st_dev == device, 'Card removed or changed'
        dst = root / rel
        assert dst.resolve().is_relative_to(root)
        if dst.is_file() and sha(dst) == record['sha256']:
            skipped += 1
            continue
        if dst.exists():
            saved = backup / rel
            saved.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(dst, saved)
            assert sha(saved) == sha(dst)
            backups += 1
        dst.parent.mkdir(parents=True, exist_ok=True)
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(dir=dst.parent, prefix='.mc-install-', delete=False) as out:
                temporary = Path(out.name)
                with src.open('rb') as inp:
                    shutil.copyfileobj(inp, out, 1024 * 1024)
                out.flush()
                os.fsync(out.fileno())
            assert sha(temporary) == record['sha256']
            os.replace(temporary, dst)
            copied += 1
        finally:
            if temporary and temporary.exists():
                temporary.unlink()
        if (i + 1) % 100 == 0:
            print(f'Copied {i + 1}/{len(sources)} assets', flush=True)
    for record in records:
        p = root / record['path']
        assert p.stat().st_size == record['bytes'] and sha(p) == record['sha256'], record['path']
    print('All installed assets verified. Checking existing data…', flush=True)
    for i, record in enumerate(before['files']):
        p = root / record['path']
        assert p.is_file() and p.stat().st_size == record['bytes'] and sha(p) == record['sha256'], 'Protected data changed: '+record['path']
        if (i + 1) % 1000 == 0:
            print(f'Checked {i + 1}/{len(before["files"])} protected files', flush=True)
    result = {'card':str(card), 'copied':copied, 'already_current':skipped,
              'asset_files_verified':len(records), 'installed_bytes':total,
              'protected_files_verified':len(before['files']), 'protected_data_unchanged':True,
              'backed_up_assets':backups, 'backup_directory':str(backup) if backups else None,
              'flashed':False, 'safely_ejected':False}
    (REPORT / 'sd-install-result.json').write_text(json.dumps(result, indent=2)+'\n')
    print(json.dumps(result, indent=2), flush=True)


if __name__ == '__main__':
    main()
