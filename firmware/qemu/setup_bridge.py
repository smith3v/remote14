"""Loopback HTTP adapter for the interactive C6 guest. Synthetic networks only."""

from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler
from socketserver import ThreadingTCPServer
import json
from pathlib import Path
import secrets
import socket
import struct
import threading

# See main/setup_request.hpp. One outstanding request fits the UART FIFO.
FRAME = struct.Struct("<QI4B32s64s")
PAGE = Path(__file__).with_name("setup.html")


def encode(session, request, form):
    for name, flag in (("cancel", 8), ("scan", 16)):
        if isinstance(form, dict) and len(form) == 1 and form.get(name) is True:
            return FRAME.pack(session, request, 0, flag, 0, 0, b"", b"")
    if not isinstance(form, dict) or set(form) != {
        "ssid", "password", "security", "once", "hidden", "approve"
    }:
        raise ValueError
    if not all(isinstance(form[k], bool) for k in ("once", "hidden", "approve")):
        raise ValueError
    if not isinstance(form["ssid"], str) or not isinstance(form["password"], str):
        raise ValueError
    name = form["ssid"].encode("utf-8")
    key = form["password"].encode("utf-8")
    security = ["Open", "WPA2", "WPA3"].index(form["security"])
    if not 1 <= len(name) <= 32 or any(c < 32 or c == 127 for c in name + key):
        raise ValueError
    if (security and not 8 <= len(key) <= 63) or (not security and key):
        raise ValueError
    flags = form["once"] | form["hidden"] << 1 | form["approve"] << 2
    return FRAME.pack(session, request, security, flags, len(name), len(key), name, key)


class Bridge:
    def __init__(self, uart):
        self.uart = uart
        self.lock = threading.Condition()
        self.session = self.pending = self.reply = None
        self.sequence = 0

    def listen(self, log):
        scan = []
        try:
            with self.uart.makefile("rb") as stream, log.open("wb", buffering=0) as output:
                for line in stream:
                    if not line.startswith(b"R14 "):
                        output.write(line)
                        continue
                    fields = line.decode("ascii").strip().split(maxsplit=4)
                    with self.lock:
                        if fields[1] == "SCAN":
                            scan.append([fields[4], int(fields[2]), int(fields[3])])
                        elif fields[1] == "NETWORKS":
                            number = int(fields[2])
                            same = self.session and self.session[0] == number
                            token = self.session[1] if same else secrets.token_hex(16)
                            self.session = (number, token, scan)
                            scan = []
                        elif fields[1] == "END":
                            self.session = None
                        elif fields[1] == "RESULT" and int(fields[2]) == self.pending:
                            self.reply = fields[3]
                        self.lock.notify_all()
        except OSError:
            pass
        finally:
            with self.lock:
                self.session = None
                self.reply = "offline"
                self.lock.notify_all()

    def submit(self, token, form):
        with self.lock:
            if not self.session or token != self.session[1]:
                return "closed"
            if self.pending is not None:
                return "busy"
            self.sequence += 1
            frame = encode(self.session[0], self.sequence, form)
            self.pending = self.sequence
            self.reply = None
            try:
                self.uart.sendall(frame)
                self.lock.wait_for(lambda: self.reply is not None, timeout=5)
                return self.reply or "offline"
            finally:
                self.pending = None


class LoopbackServer(ThreadingTCPServer):
    # Binding a numeric loopback address needs no reverse DNS lookup.
    daemon_threads = True
    allow_reuse_address = True


class Handler(BaseHTTPRequestHandler):
    def setup(self):
        super().setup()
        self.connection.settimeout(4)

    def log_message(self, *args):
        pass  # Never log browser input.

    def send(self, code, body, mime="application/json"):
        self.send_response(code)
        self.send_header("Content-Type", mime + "; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline'; "
                         "style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; "
                         "form-action 'none'; base-uri 'none'")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.headers.get("Host") != self.server.host:
            return self.send(403, b"{}")
        if self.path == "/":
            return self.send(200, PAGE.read_bytes(), "text/html")
        if self.path != "/session":
            return self.send(404, b"{}")
        with self.server.bridge.lock:
            session = self.server.bridge.session
        if not session:
            return self.send(409, b"{}")
        self.send(200, json.dumps(dict(token=session[1], scan=session[2])).encode())

    def do_POST(self):
        if (self.path != "/setup" or self.headers.get("Host") != self.server.host
                or self.headers.get("Origin") != "http://" + self.server.host
                or self.headers.get_content_type() != "application/json"
                or "Transfer-Encoding" in self.headers):
            return self.send(403, b"{}")
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= 1024:
                raise ValueError
            form = json.loads(self.rfile.read(size))
            result = self.server.bridge.submit(self.headers.get("X-Setup"), form)
        except (ValueError, RecursionError):
            result = "invalid"
        except OSError:
            result = "offline"
        status = {"closed": 409, "busy": 409, "offline": 503, "storage": 503,
                  "full": 422, "security": 422, "invalid": 422, "approval": 422}
        self.send(status.get(result, 200), json.dumps({"result": result}).encode())


@contextmanager
def serve(uart, log, port=1414):
    with LoopbackServer(("127.0.0.1", port), Handler) as server:
        server.host = "127.0.0.1:%d" % server.server_address[1]
        server.bridge = Bridge(uart)
        reader = threading.Thread(target=server.bridge.listen, args=(log,), daemon=True)
        http = threading.Thread(target=server.serve_forever, daemon=True)
        reader.start()
        http.start()
        try:
            print(f"Wi-Fi setup: http://{server.host} (Settings > Setup)", flush=True)
            yield "http://" + server.host
        finally:
            server.shutdown()
            if reader.is_alive():
                try:
                    uart.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass  # QEMU has already closed the guest socket.
            reader.join(2)
