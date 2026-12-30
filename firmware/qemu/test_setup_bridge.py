"""Run HTTP requests against a real C6 guest with a disposable flash image."""

from http.client import HTTPConnection
import json
import struct
from urllib.parse import urlsplit


def exercise(display, origin, phase):
    display.settimeout(8)
    stream = display.makefile("rb")
    screen = bytearray(480 * 480 * 2)

    def pair():
        return struct.unpack("<HH", stream.read(4))

    def receive(marker=65535):
        while True:
            x, y = pair()
            if x == marker:
                return
            if x in (65534, 65535):
                continue
            w, h = pair()
            assert x + w <= 480 and y + h <= 480
            data = bytearray()
            while len(data) < w * h * 2:
                n, pixel = pair()
                data.extend(struct.pack("<H", pixel) * n)
            assert len(data) == w * h * 2
            for line in range(h):
                pos = ((line + y) * 480 + x) * 2
                screen[pos:pos + 2*w] = data[line*2*w:(line+1)*2*w]

    def tap(x, y):
        for kind in (0, 2):
            display.sendall(struct.pack("<HHH", kind, x, y))
            receive(65534)

    def label(row):
        return b"".join(screen[(y*480+330)*2:(y*480+446)*2]
                        for y in range(110+75*row, 141+75*row))

    def request(path, status, form=None, token="", source=origin):
        http = HTTPConnection(urlsplit(origin).netloc, timeout=8)
        try:
            headers = {"Origin": source, "X-Setup": token, "Content-Type": "application/json"}
            http.request("POST" if form else "GET", path, json.dumps(form) if form else None, headers)
            reply = http.getresponse()
            body = reply.read()
            assert b"test-only-credential" not in body
            assert reply.status == status, (path, status, reply.status)
            return json.loads(body) if path != "/" else body
        finally:
            http.close()

    receive()
    request("/session", 409)
    tap(100, 400)
    saved, unknown = label(0), label(2)
    assert saved != unknown
    if phase > 1:
        assert label(3) == unknown, "Use once survived reboot"
        tap(400, 430)
        assert label(0) == saved, "Missing saved manual hotspot"
        if phase == 3:
            return

    tap(190, 430)
    assert b"Wi-Fi setup" in request("/", 200)
    session = request("/session", 200)
    assert ["Phone", 2, -62] in session["scan"]
    token = session["token"]
    form = dict(ssid="Offline hotspot", password="test-only-credential", security="WPA2",
                hidden=True, once=False, approve=False)
    if phase == 1:
        assert request("/setup", 200, {"scan": True}, token)["result"] == "scanned"
        receive()
        assert request("/session", 200) == session
        request("/setup", 403, form, token, "http://example.invalid")
        request("/setup", 409, form)
        request("/setup", 422, dict(form, ssid="x"*33), token)
        request("/setup", 422, dict(form, ssid="Guest", security="Open", password=""), token)
        receive()
        request("/setup", 200, {"cancel": True}, token)
        receive()
        tap(190, 430)
        request("/setup", 409, form, token)
        token = request("/session", 200)["token"]
        for password, expected in (("wrong-test-key", "rejected"), ("synthetic", "portal")):
            gym = dict(form, ssid="Gym", password=password, hidden=False, once=True)
            assert request("/setup", 200, gym, token)["result"] == expected
            receive()
            tap(190, 430)
            token = request("/session", 200)["token"]
        assert request("/setup", 200, form, token)["result"] == "waiting"
        receive()
        assert label(0) == saved
    else:
        temp = dict(form, ssid="Borrowed", password="synthetic", hidden=False, once=True)
        assert request("/setup", 200, temp, token)["result"] == "connected"
        receive()
        assert label(3) not in (saved, unknown)
    request("/session", 409)
    request("/setup", 409, form, token)
