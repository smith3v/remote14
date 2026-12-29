"""Exercise the IDF esptool adapter without opening any serial devices."""

import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import call, patch

import backup


class BackupTest(unittest.TestCase):
    port = "/dev/cu.fake"
    data = bytes(range(256)) * 65536

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.directory = Path(tmp.name) / "private backups"
        detect = patch.object(backup.esptool, "detect_chip", autospec=True)
        self.detect = detect.start()
        self.addCleanup(detect.stop)
        self.rom = self.detect.return_value
        self.rom.CHIP_NAME = "ESP32-C6"
        self.rom.secure_download_mode = False
        self.stub = self.rom.run_stub.return_value
        self.stub.secure_download_mode = False
        self.stub.flash_id.return_value = 0x1840EF
        self.stub.read_flash.return_value = self.data

    def save(self):
        return backup.backup(self.port, self.directory)

    def test_verified_copy(self):
        path, digest = self.save()
        self.detect.assert_called_once_with(port=self.port)
        self.rom.run_stub.assert_called_once_with()
        self.stub.flash_set_parameters.assert_called_once_with(len(self.data))
        self.assertEqual(self.stub.read_flash.call_args_list, [call(0, len(self.data))] * 2)
        self.stub.hard_reset.assert_called_once_with()
        self.rom._port.close.assert_called_once_with()
        self.assertEqual(path.suffix, ".bin")
        self.assertEqual(path.read_bytes(), self.data)
        self.assertEqual(digest, hashlib.sha256(self.data).hexdigest())
        self.assertEqual(path.stat().st_mode & 0o077, 0)
        self.assertNotEqual(path, self.save()[0])
        self.assertEqual(len(list(self.directory.iterdir())), 2)

    def test_wrong_device(self):
        self.rom.CHIP_NAME = "ESP32-S3"
        with self.assertRaises(ValueError):
            self.save()
        self.rom.run_stub.assert_not_called()
        self.rom.CHIP_NAME = "ESP32-C6"
        self.stub.flash_id.return_value = 0x1740EF
        with self.assertRaises(ValueError):
            self.save()
        self.stub.read_flash.assert_not_called()

    def test_failed_or_different_reads(self):
        for reads in ([b""], [self.data, b""], [self.data, self.data[:-1] + b"x"],
                      [self.data, OSError("disconnected")], [self.data, KeyboardInterrupt()]):
            self.stub.read_flash.side_effect = reads
            with self.assertRaises((ValueError, OSError, KeyboardInterrupt)):
                self.save()
            self.assertEqual(list(self.directory.iterdir()), [])
        self.assertEqual(self.rom._port.close.call_count, 5)

    def test_disk_corruption(self):
        with patch.object(Path, "read_bytes", return_value=b"damaged"):
            with self.assertRaises(ValueError):
                self.save()
        self.assertEqual(list(self.directory.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
