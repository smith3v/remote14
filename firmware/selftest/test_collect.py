"""No serial dependency or USB access needed."""
import io
import json
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch, MagicMock

import collect


def log():
    def mem(phase):
        return f"R14ST MEM {phase} 300000 250000 210000 280000 240000 210000 5100\n".encode()
    lines = [b"private boot data\n", b"R14ST BEGIN 123456789abc " + b"a"*64 + b"\n"]
    lines.extend(map(mem, ("startup", "display", "menu", "baseline")))
    for i in range(1, 6):
        lines.extend(map(mem, ("active", "reset", "menu", "idle")))
        lines.append(f"R14ST CYCLE {i} 100 20 80\n".encode())
    return lines + [b"R14ST DONE\n"]


class CollectorTests(unittest.TestCase):
    def setUp(self):
        sink = patch("sys.stdout", new_callable=io.StringIO)
        sink.start()
        self.addCleanup(sink.stop)

    def test_strict_sequence(self):
        lines = log()
        for index, bad in [(1, b"R14ST EMULATED"), (2, lines[3]), (5, lines[1]),
                           (6, b"ESP-ROM:esp32c6"), (6, b"Guru Meditation Error"),
                           (7, b"remote14 allocation failed"), (8, b"R14ST FAIL touch-i2c"),
                           (9, lines[9].replace(b"5100", b"0")),
                           (10, b"R14ST CYCLE 1 99 10 80"), (10, b"R14ST CYCLE 1 100 20 10"),
                           (10, b"R14ST CYCLE 1 100 -1 80"), (-1, b"noise")]:
            broken = lines.copy()
            broken[index] = bad
            with self.subTest(index=index, bad=bad), self.assertRaises(collect.Failure):
                collect.parse(broken, {})
        with self.assertRaises(collect.Failure):
            collect.parse(lines, {}, emulated=True)
        with self.assertRaisesRegex(collect.Failure, "image-changed"):
            collect.parse(lines, {}, ["123456789abc", "b"*64])
        with self.assertRaisesRegex(collect.Failure, "incomplete"):
            collect.parse(lines[:-3], {})

    def test_no_reset(self):
        events = []

        class Fake:
            def __setattr__(self, key, value):
                events.append((key, value))

            def open(self):
                events.append("open")

        collect.open_without_reset(Fake(), "test")
        self.assertEqual(events, [("port", "test"), ("rts", True), ("dtr", True),
                                  "open", ("rts", False), ("dtr", False)])

    def test_fragmented_reads(self):
        link = MagicMock()
        line = log()[2]
        link.read_until.side_effect = [line[:2], b"", line[2:10], line[10:]]
        self.assertEqual(next(collect.serial_lines(link)), line)

    def test_timeouts(self):
        with patch("collect.time.monotonic", side_effect=[0, 100]):
            with self.assertRaisesRegex(collect.Failure, "timeout"):
                next(collect.serial_lines(None))
        with patch("collect.time.monotonic", side_effect=[0, 200]):
            with self.assertRaisesRegex(collect.Failure, "port-timeout"):
                collect.wait_port(None, False)

    def test_three_connections_and_failure_replaces_success(self):
        serial = MagicMock()
        link = serial.Serial.return_value.__enter__.return_value
        port = "/dev/cu.usbmodemFAKE"
        device = SimpleNamespace(device=port, serial_number="private")
        listing = SimpleNamespace(comports=lambda: [device])
        modules = {"serial": serial, "serial.tools": MagicMock(), "serial.tools.list_ports": listing}
        with tempfile.TemporaryDirectory() as folder, patch.dict("sys.modules", modules), \
                patch.object(collect, "wait_port") as wait:
            out = Path(folder)
            link.read_until.side_effect = log()*3
            self.assertEqual(collect.main(port, out), 0)
            self.assertEqual([c.args[1] for c in wait.call_args_list], [False, True]*3)
            self.assertEqual(link.open.call_count, 3)
            link.write.assert_not_called()
            self.assertFalse(link.dtr or link.rts)
            data = json.loads((out / "results.json").read_text())
            self.assertEqual(data["status"], "COMPLETE")
            self.assertEqual(len(data["boots"]), 3)
            for boot in data["boots"]:
                self.assertTrue(boot["complete"])
                self.assertEqual(sum(c["taps"] for c in boot["cycles"]), 500)
            for file in out.iterdir():
                self.assertNotIn("private", file.read_text())
                self.assertNotIn(port, file.read_text())
            for error in [OSError("private"), b"R14ST FAIL private\n", b"x"*512]:
                link.read_until.side_effect = log() + [error]
                self.assertEqual(collect.main(port, out), 1)
                self.assertIn("FAIL", (out / "report.md").read_text())
                self.assertNotIn("private", (out / "results.json").read_text())


if __name__ == "__main__":
    unittest.main()
