"""SDK admission: only a reviewed archive, and only entries inside gui-forms-sdk/, are restored."""
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import tarfile
import tempfile
import unittest
from unittest import mock

SPEC = importlib.util.spec_from_file_location("sdk", Path(__file__).resolve().parents[1] / "scripts/restore-gui-forms-sdk.py")
SDK = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(SDK)
CONFIG = "gui-forms-sdk/lib/cmake/GUIForms/GUIFormsConfig.cmake"


def entry(name, data=b"", kind=tarfile.REGTYPE, link=""):
    info = tarfile.TarInfo(name)
    info.type = kind
    info.linkname = link
    info.size = len(data) if kind == tarfile.REGTYPE else 0
    return info, (io.BytesIO(data) if kind == tarfile.REGTYPE else None)


def archive_bytes(entries):
    stream = io.BytesIO()
    with tarfile.open(fileobj=stream, mode="w:gz") as bundle:
        for info, data in entries:
            bundle.addfile(info, data)
    return stream.getvalue()


class SdkAdmission(unittest.TestCase):
    def members(self, entries):
        with tarfile.open(fileobj=io.BytesIO(archive_bytes(entries))) as bundle:
            return [member.name for member in SDK.validated_members(bundle)]

    def test_admits_the_sdk_tree(self):
        names = self.members([entry(CONFIG, b"x"), entry("gui-forms-sdk/lib/libgui.a", b"y")])
        self.assertEqual(names, [CONFIG, "gui-forms-sdk/lib/libgui.a"])

    def test_rejects_paths_outside_the_sdk_and_special_entries(self):
        for bad in (entry("outside", b"x"), entry("gui-forms-sdk/../outside", b"x"), entry("/abs", b"x"),
                    entry("gui-forms-sdk\\x", b"x"), entry("gui-forms-sdk/dev", kind=tarfile.CHRTYPE),
                    entry("gui-forms-sdk/hard", kind=tarfile.LNKTYPE, link="gui-forms-sdk/lib"),
                    entry("gui-forms-sdk/up", kind=tarfile.SYMTYPE, link="../../etc"),
                    entry("gui-forms-sdk/abs", kind=tarfile.SYMTYPE, link="/etc")):
            with self.subTest(name=bad[0].name), self.assertRaises(ValueError):
                self.members([entry(CONFIG, b"x"), bad])

    def test_rejects_an_archive_without_the_package_config(self):
        with self.assertRaises(ValueError):
            self.members([entry("gui-forms-sdk/lib/libgui.a", b"y")])

    def restore_with(self, sdks, data):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            lock = root / "lock.json"
            lock.write_text(json.dumps({"repository": "r", "commit": "c", "caches": {}, "sdks": sdks}))
            archive = root / "sdk.tar.gz"
            archive.write_bytes(data)
            with mock.patch.object(SDK, "LOCK", lock):
                prefix = SDK.restore("linux-x64", archive, root / "out")
                return prefix is not None and (prefix / "lib/cmake/GUIForms/GUIFormsConfig.cmake").is_file()

    def test_restores_a_reviewed_archive(self):
        data = archive_bytes([entry(CONFIG, b"x")])
        sdks = {"linux-x64": {"asset": "gui-forms-sdk-linux-x64.tar.gz", "sha256": hashlib.sha256(data).hexdigest()}}
        self.assertTrue(self.restore_with(sdks, data))

    def test_a_digest_mismatch_is_an_error(self):
        data = archive_bytes([entry(CONFIG, b"x")])
        sdks = {"linux-x64": {"asset": "gui-forms-sdk-linux-x64.tar.gz", "sha256": "0" * 64}}
        with self.assertRaises(ValueError):
            self.restore_with(sdks, data)

    def test_no_recorded_digest_compiles_the_source(self):
        self.assertFalse(self.restore_with({}, archive_bytes([entry(CONFIG, b"x")])))


if __name__ == "__main__":
    unittest.main()
