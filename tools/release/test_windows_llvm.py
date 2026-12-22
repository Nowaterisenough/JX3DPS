import hashlib
from pathlib import Path
import tempfile
import unittest

from windows_llvm import installer, verify


def release(version, **options):
    asset = dict(name=f"LLVM-{version}-win64.msi", state="uploaded", size=128)
    return dict(dict(tag_name="llvmorg-" + version, draft=False, prerelease=False,
                     assets=[asset]), **options)


class WindowsLLVMTest(unittest.TestCase):
    def test_missing_latest_binary_and_unstable_versions(self):
        releases = [release("23.1.8", assets=[]), release("24.0.0-rc1"),
                    release("24.0.0", draft=True), release("23.1.9", prerelease=True),
                    release("23.1.6"), release("23.1.7")]
        tag, asset = installer(releases)
        self.assertEqual(tag, "llvmorg-23.1.7")
        self.assertEqual(asset["name"], "LLVM-23.1.7-win64.msi")
        self.assertEqual(installer([release("23.1.9"), release("23.1.10")])[0], "llvmorg-23.1.10")

    def test_incomplete_or_wrong_asset(self):
        for patch in (dict(size=0), dict(state="starter"), dict(name="LLVM-23.1.8-woa64.msi"),
                      dict(name="LLVM-23.1.7-win64.msi")):
            entry = release("23.1.8")
            entry["assets"][0].update(patch)
            with self.assertRaisesRegex(ValueError, "No stable LLVM"):
                installer([entry])

    def test_size_and_digest(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "test.msi"
            path.write_bytes(b"test")
            asset = dict(size=4, digest="sha256:" + hashlib.sha256(b"test").hexdigest())
            verify(path, asset)
            for patch in (dict(size=5), dict(digest=None), dict(digest="sha256:" + "0" * 64)):
                with self.assertRaises(ValueError):
                    verify(path, {**asset, **patch})
