import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("release_packages", Path(__file__).resolve().parents[1] / "scripts/ci/Merge-ReleasePackages.py")
packages = importlib.util.module_from_spec(spec)
spec.loader.exec_module(packages)


class ReleasePackagesTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.source = Path(self.temporary.name) / "source"
        self.output = Path(self.temporary.name) / "release"
        self.source.mkdir()
        self.version = "1.2.3"
        self.commit = "a" * 40
        self.setup = "NestZip-windows-x64.exe"
        (self.source / self.setup).write_bytes(b"ucrt-setup")
        (self.source / "build-info.json").write_text(json.dumps({
            "version": self.version, "commit": self.commit, "toolchain": "ucrt",
            "architecture": "x64", "qtVersion": "6.12.1", "compilerId": "GNU",
            "compilerVersion": "1.2.3", "smokeTest": "passed",
        }))
        self.checksums()

    def checksums(self):
        (self.source / "SHA256SUMS.txt").write_text("\n".join(
            f"{packages.digest(self.source / name)}  {name}" for name in (self.setup, "build-info.json")) + "\n")

    def assemble(self):
        packages.assemble(self.source, self.output, self.version, self.commit)

    def test_extra_artifact_is_rejected(self):
        (self.source / "extra.zip").write_bytes(b"unexpected")
        with self.assertRaises(ValueError):
            self.assemble()

    def test_renamed_release_only_ships_nestzip_packages(self):
        self.assemble()
        self.assertFalse(list(self.output.glob("7ZipContext-*")))
        checksums = (self.output / "SHA256SUMS.txt").read_text().splitlines()
        self.assertEqual(len(checksums), 2)
        self.assertEqual((self.output / self.setup).read_bytes(), b"ucrt-setup")
        for line in checksums:
            checksum, name = line.split("  ", 1)
            self.assertEqual(checksum, packages.digest(self.output / name))

    def test_tampered_package_is_rejected_before_output(self):
        (self.source / self.setup).write_bytes(b"damaged")
        with self.assertRaisesRegex(ValueError, "Checksum mismatch"):
            self.assemble()
        self.assertFalse(self.output.exists())

    def test_mismatched_identity_is_rejected_even_with_valid_hash(self):
        path = self.source / "build-info.json"
        original = json.loads(path.read_text())
        for key, value in {"version": "1.2.4", "commit": "b" * 40, "toolchain": "other", "qtVersion": "6.13.0",
                           "compilerId": "other", "smokeTest": "failed"}.items():
            with self.subTest(key=key):
                path.write_text(json.dumps(original | {key: value}))
                self.checksums()
                with self.assertRaisesRegex(ValueError, "identity"):
                    self.assemble()
                self.assertFalse(self.output.exists())

    def test_missing_checksums_is_rejected(self):
        (self.source / "SHA256SUMS.txt").unlink()
        with self.assertRaises(ValueError):
            self.assemble()
        self.assertFalse(self.output.exists())

    def test_duplicate_or_traversal_checksum_is_rejected(self):
        path = self.source / "SHA256SUMS.txt"
        original = path.read_text()
        for extra in (original.splitlines()[0], "a" * 64 + "  ../other.exe"):
            path.write_text(original + extra + "\n")
            with self.assertRaisesRegex(ValueError, "checksum entry"):
                self.assemble()
            self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
