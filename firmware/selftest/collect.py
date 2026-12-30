"""Read-only USB collector. Never persist raw serial lines or device identifiers."""
import json
from pathlib import Path
import re
import sys
import time

FIELDS = "internal_free internal_min largest dma_free dma_min dma_largest stack_min".split()
FAILURES = {"allocation", "power-cycle-required", "display", "board", "usb-only-required",
            "power-status", "physical-button", "touch-i2c", "touch-report", "no-score-flush",
            "scenario", "counters"}
OUTPUT = Path(__file__).resolve().parents[1] / "build/selftest"


class Failure(Exception):
    pass


def records(lines):
    started = False
    for raw in lines:
        if any(s in raw for s in (b"Guru Meditation", b"panic'ed", b"allocation failed",
                                  b"abort() was called", b"assert failed", b"Rebooting...")):
            raise Failure("firmware-error")
        if started and (b"ESP-ROM:" in raw or b"rst:0x" in raw or b"Calling app_main" in raw):
            raise Failure("reset")
        if b"R14ST" not in raw:
            continue
        started = True
        parts = raw.decode("ascii", "replace").split()
        if parts[:1] != ["R14ST"]:
            raise Failure("bad-record")
        if parts[1:2] == ["FAIL"]:
            reason = parts[-1]
            if reason in FAILURES or re.fullmatch(r"cycle-[1-5]-line-[0-9]{1,4}", reason):
                raise Failure(reason)
            raise Failure("device-error")
        yield parts[1:]
    raise Failure("incomplete")


def numbers(parts, size):
    if len(parts) != size or any(not re.fullmatch("[0-9]{1,9}", p) for p in parts):
        raise Failure("bad-values")
    return list(map(int, parts))


def parse(lines, boot, expected=None, emulated=False):
    stream = records(lines)
    header = next(stream)
    if emulated:
        if header != ["EMULATED"]:
            raise Failure("expected-emulator")
    else:
        if (len(header) != 3 or header[0] != "BEGIN" or not re.fullmatch("[0-9a-f]{12}", header[1])
                or not re.fullmatch("[0-9a-f]{64}", header[2])):
            raise Failure("expected-device")
        if expected and header[1:] != expected:
            raise Failure("image-changed")
        boot["image"] = header[1:]

    def memory(phase):
        fields = next(stream)
        if fields[:2] != ["MEM", phase]:
            raise Failure("expected-" + phase)
        values = numbers(fields[2:], 7)
        if not all(values) or max(values) > 512 * 1024:
            raise Failure("memory-range")
        return dict(zip(FIELDS, values))

    for phase in ("startup", "display", "menu", "baseline"):
        boot[phase] = memory(phase)
    boot["cycles"] = []
    for i in range(1, 6):
        cycle = {p: memory(p) for p in ("active", "reset", "menu", "idle")}
        fields = next(stream)
        if fields[:3] != ["CYCLE", str(i), "100"]:
            raise Failure("cycle-count")
        action, frame = numbers(fields[3:], 2)
        if not 0 < action <= frame:
            raise Failure("timing")
        cycle.update(taps=100, max_action_us=action, max_frame_us=frame)
        boot["cycles"].append(cycle)
        print(f"Cycle {i}/5 complete", flush=True)
    if next(stream) != ["DONE"]:
        raise Failure("missing-done")
    boot["complete"] = True


def serial_lines(link):
    deadline = time.monotonic() + 30
    raw = b""
    while time.monotonic() < deadline:
        raw += link.read_until(b"\n", 512 - len(raw))
        if raw.endswith(b"\n"):
            if b"R14ST" in raw:
                deadline = time.monotonic() + 90
            yield raw
            raw = b""
        elif len(raw) >= 512:
            raise Failure("overlong-line")
    raise Failure("timeout")


def open_without_reset(link, port):
    # Mirror esp-idf-monitor --no-reset. Release RTS before DTR.
    link.port = port
    link.rts = True
    link.dtr = True
    link.open()
    link.rts = False
    link.dtr = False


def wait_port(path, present):
    deadline = time.monotonic() + 180
    while time.monotonic() < deadline:
        if path.exists() == present:
            return
        time.sleep(0.2)
    raise Failure("port-timeout")


def collect(port, boots):
    import serial
    from serial.tools.list_ports import comports

    path = Path(port)
    identity = None
    for i in range(3):
        print(f"Boot {i+1}/3. Disconnect USB and wait for the next prompt.", flush=True)
        wait_port(path, False)
        print("Connect USB now. Leave the screen and buttons untouched.", flush=True)
        wait_port(path, True)
        with serial.Serial(port=None, baudrate=115200, timeout=0.5, exclusive=True) as link:
            open_without_reset(link, port)
            current = next((p.serial_number for p in comports() if p.device == port), None)
            if i and current != identity:
                raise Failure("device-changed")
            identity = current
            boot = {}
            boots.append(boot)
            parse(serial_lines(link), boot, boots[0]["image"] if i else None)


def save(report, out):
    out.mkdir(parents=True, exist_ok=True)
    rows = ["# Remote14 USB self-test", "", report["status"] + " " + report.get("reason", ""),
            "", "USB only, radios off, brightness 0x60. Synthetic input. Memory in bytes.",
            "Confirm actual power removal, pixels, physical controls and memory margins separately.",
            "", "|Boot|Cycle|Idle free|Largest|DMA free|DMA largest|Min free|DMA min|Stack min|Action µs|Frame µs|",
            "|---|---|---|---|---|---|---|---|---|---|---|"]
    for i, boot in enumerate(report["boots"], 1):
        for j, cycle in enumerate([{"idle": boot.get("baseline")}] + boot.get("cycles", [])):
            if not cycle["idle"]:
                continue
            values = [i, j] + [cycle["idle"][k] for k in (
                "internal_free", "largest", "dma_free", "dma_largest", "internal_min", "dma_min", "stack_min")]
            values += [cycle.get("max_action_us", "-"), cycle.get("max_frame_us", "-")]
            rows.append("|" + "|".join(map(str, values)) + "|")
    if report["boots"] and "image" in report["boots"][0]:
        commit, elf = report["boots"][0]["image"]
        rows.extend(["", f"Revision {commit}, ELF SHA-256 {elf}"])
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    (out / "report.md").write_text("\n".join(rows) + "\n", encoding="utf8")


def main(port, out=OUTPUT):
    report = {"boots": [], "status": "INCOMPLETE"}
    save(report, out)
    try:
        collect(port, report["boots"])
        report["status"] = "COMPLETE"
    except Failure as err:
        report.update(status="FAIL", reason=str(err))
    except (OSError, ValueError):
        report.update(status="FAIL", reason="serial-error")
    except KeyboardInterrupt:
        report.update(status="INCOMPLETE", reason="interrupted")
    finally:
        save(report, out)
    print(report["status"], report.get("reason", ""), out)
    return int(report["status"] != "COMPLETE")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--emulated-log":
        parse(Path(sys.argv[2]).read_bytes().splitlines(), {}, emulated=True)
    else:
        sys.exit(main(sys.argv[1]))
