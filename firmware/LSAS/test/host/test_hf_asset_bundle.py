import json
from pathlib import Path
import tempfile
import unittest
from hf_asset_bundle import NAMES, stage, verify


class BundleTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source = self.root / "source"
        self.source.mkdir()
        for name in NAMES:
            (self.source / name).write_bytes(b"test coefficient bytes")
        self.bundle = self.root / "bundle"

    def test_copy_and_no_overwrite(self):
        self.assertEqual(stage(self.source, self.bundle), 25 * 22)
        self.assertEqual(verify(self.bundle), 25 * 22)
        with self.assertRaises(FileExistsError):
            stage(self.source, self.bundle)

    def test_missing_source_preflight(self):
        (self.source / NAMES[0]).unlink()
        with self.assertRaises(ValueError):
            stage(self.source, self.bundle)
        self.assertFalse(self.bundle.exists())

    def test_corrupt_and_symlink(self):
        stage(self.source, self.bundle)
        asset = self.bundle / NAMES[0]
        asset.write_bytes(b"changed")
        with self.assertRaises(ValueError):
            verify(self.bundle)
        asset.unlink()
        asset.symlink_to(self.source / NAMES[0])
        with self.assertRaises(ValueError):
            verify(self.bundle)

    def test_manifest_traversal_duplicate_schema(self):
        stage(self.source, self.bundle)
        path = self.bundle / "manifest.json"
        original = path.read_text()
        for mutation in ("traversal", "duplicate", "schema", "object"):
            manifest = json.loads(original)
            if mutation == "traversal": manifest["files"][0]["name"] = "../ionos01.bin"
            if mutation == "duplicate": manifest["files"][1] = manifest["files"][0]
            if mutation == "schema": manifest["schema"] = 2
            if mutation == "object": manifest["files"][0] = None
            path.write_text(json.dumps(manifest))
            with self.assertRaises(ValueError):
                verify(self.bundle)


if __name__ == "__main__":
    unittest.main()
