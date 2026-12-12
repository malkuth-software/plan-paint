"""The Windows package's target (scripts/package-windows.py): the archive and the manifest follow the
architecture, x64 unless HARNESS_WINDOWS_ARCH or --arch names arm64."""
import importlib.util
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

SCRIPTS = Path(__file__).resolve().parents[1] / "scripts"
sys.path.insert(0, str(SCRIPTS))
SPEC = importlib.util.spec_from_file_location("package_windows", SCRIPTS / "package-windows.py")
package_windows = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(package_windows)


class ArchitectureTests(unittest.TestCase):
    def test_the_default_is_the_named_target_else_x64(self):
        with patch.dict(os.environ, {"HARNESS_WINDOWS_ARCH": "arm64"}):
            self.assertEqual(package_windows.default_arch(), "arm64")
        with patch.dict(os.environ, {"HARNESS_WINDOWS_ARCH": ""}):
            self.assertEqual(package_windows.default_arch(), "x64")
        with patch.dict(os.environ, {"HARNESS_WINDOWS_ARCH": "ia64"}):
            self.assertEqual(package_windows.default_arch(), "x64")

    def test_the_archive_is_named_by_its_target(self):
        self.assertEqual(package_windows.archive_name("1.1.44", "x64"), "plan-paint-1.1.44-windows-x64.zip")
        self.assertEqual(package_windows.archive_name("1.1.44", "arm64"), "plan-paint-1.1.44-windows-arm64.zip")


if __name__ == "__main__":
    unittest.main()
