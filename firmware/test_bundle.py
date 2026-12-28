"""Exercise the actual packaged CI output without connecting to a board."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import bundle


class BundleTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name) / "download with spaces"
        shutil.copytree("build/c6/bundle", self.directory)
        mock = patch.object(subprocess, "run")
        self.run_tool = mock.start()
        self.addCleanup(mock.stop)

    def test_flash_verified_copy(self):
        def check(command, *, cwd, check):
            self.assertTrue(check)
            self.assertEqual(command[1:], ["-I", "-m", "esptool", "--chip", "esp32c6",
                                          "--port", "test-port", "write_flash", "@flash_args"])
            self.assertNotEqual(cwd, self.directory)
            (self.directory / "remote14.bin").write_bytes(b"changed")
            bundle.verify(cwd)

        self.run_tool.side_effect = check
        bundle.flash(self.directory, "test-port")
        self.run_tool.assert_called_once()

    def test_no_write_on_damage(self):
        for name in ("remote14.bin", "SHA256SUMS", "COMMIT"):
            with self.subTest(name=name):
                path = self.directory / name
                original = path.read_bytes()
                path.write_bytes(original[:-1] + b"X")
                with self.assertRaises(ValueError):
                    bundle.flash(self.directory, "test-port")
                path.write_bytes(original)
        (self.directory / "ota_data_initial.bin").unlink()
        with self.assertRaises(FileNotFoundError):
            bundle.flash(self.directory, "test-port")
        self.run_tool.assert_not_called()

    def test_reject_changed_offset_even_with_matching_hashes(self):
        args = self.directory / "flash_args"
        args.write_text(args.read_text().replace("0xe000", "0x9000"))
        (self.directory / "SHA256SUMS").write_text(bundle.manifest(self.directory))
        with self.assertRaisesRegex(ValueError, "flash arguments"):
            bundle.flash(self.directory, "test-port")
        self.run_tool.assert_not_called()


if __name__ == "__main__":
    unittest.main()
