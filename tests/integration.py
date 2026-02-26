"""Black-box v1 tests. Uses only Python's standard library and a built lanfile."""
import hashlib
import os
from pathlib import Path
import re
import socket
import struct
import subprocess
import tempfile
import time
import unittest

EXE = Path(os.environ.get("LANFILE", "./lanfile")).resolve()
HOST = "127.0.0.1"
PORT = 50505
MIB = 1024 * 1024


def exact(peer, count):
    data = bytearray()
    while len(data) < count:
        block = peer.recv(count - len(data))
        if not block:
            raise EOFError("Receiver disconnected")
        data.extend(block)
    return bytes(data)


def connect():
    return socket.create_connection((HOST, PORT), timeout=5)


def request(peer, code, name, data, size=None):
    assert exact(peer, 1) == b"\x01"
    header = struct.pack("!4s8sBQ32s", b"LNF1", code.encode(), len(name),
                         len(data) if size is None else size, hashlib.sha256(data).digest())
    for block in (header[:7], header[7:], name):
        peer.sendall(block)
    return exact(peer, 1)[0]


class Transfer(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.out = self.root / "received"
        self.parts = self.out / ".partial"
        self.start_receiver()

    def start_receiver(self):
        self.server = subprocess.Popen([EXE, "receive"], cwd=self.root,
                                       stdout=subprocess.PIPE, text=True, encoding="utf-8")
        self.addCleanup(self.stop_receiver, self.server)
        for line in self.server.stdout:
            if line.startswith("Session code"):
                self.code = line.split()[-1]
                self.assertRegex(self.code, r"^[0-9]{8}$")
            if line.startswith("Ready"):
                return
        self.fail("Receiver did not start")

    @staticmethod
    def stop_receiver(server):
        if server.poll() is None:
            server.terminate()
            server.wait(timeout=5)
        server.stdout.close()

    def command(self, name, *args):
        return [EXE, "send", HOST, self.code, name, *args]

    def send(self, name, *args, success=True):
        r = subprocess.run(self.command(name, *args), cwd=self.root, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        self.assertEqual(r.returncode == 0, success, r.stdout)
        return r.stdout

    def test_binary_empty_duplicate_conflict(self):
        for name, data in [("empty", b""), ("résumé 1.zip", os.urandom(3 * 65536 + 17))]:
            source = self.root / name
            source.write_bytes(data)
            self.assertIn("Verified and saved", self.send(name))
            self.assertIn("Already received", self.send(name))
            source.write_bytes(b"X" * (len(data) or 1))
            self.assertIn("conflict", self.send(name, success=False))
            self.assertEqual((self.out / name).read_bytes(), data)
        self.assertFalse(list(self.parts.iterdir()))

    def test_header_rejection(self):
        for name in [b"", b"../escape", b"a\\b", b"/abs", b"..", b"CON.txt", b"Lpt1",
                     b"x:y", b".Partial", b"x ", b"foo.", b"\0", b"\x1b", b"\xc0\x80",
                     b"\xed\xa0\x80", b"\xf4\x90\x80\x80", b"COM\xc2\xb9.txt"]:
            with connect() as peer:
                self.assertEqual(request(peer, self.code, name, b""), 13, name)
        with connect() as peer:
            wrong = f"{(int(self.code)+1)%100000000:08}"
            self.assertEqual(request(peer, wrong, b"ok", b""), 12)
        with connect() as peer:
            self.assertEqual(request(peer, self.code, b"big", b"", 2**61), 11)
        self.assertFalse(list(self.parts.iterdir()))
        self.assertEqual(list(self.out.iterdir()), [self.parts])

    def test_no_space(self):
        with connect() as peer:
            self.assertEqual(request(peer, self.code, b"huge", b"", 2**60), 16)
        self.assertFalse((self.out / "huge").exists())

    def test_late_conflict(self):
        with connect() as peer:
            self.assertEqual(request(peer, self.code, b"late", b"abc"), 2)
            self.assertEqual(exact(peer, 8), bytes(8))
            (self.out / "late").write_bytes(b"mine")
            peer.sendall(b"abc")
            self.assertEqual(exact(peer, 1)[0], 14)
        self.assertEqual((self.out / "late").read_bytes(), b"mine")

    @unittest.skipIf(os.name == "nt", "Unix link fixtures")
    def test_links(self):
        outside = self.root / "outside"
        outside.write_bytes(b"private")
        (self.out / "link").symlink_to(outside)
        (self.root / "link").write_bytes(b"private")
        self.send("link", success=False)
        self.stop_receiver(self.server)
        self.parts.rmdir()
        self.parts.symlink_to(self.root)
        r = subprocess.run([EXE, "receive"], cwd=self.root, capture_output=True, timeout=5)
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(outside.read_bytes(), b"private")


if __name__ == "__main__":
    unittest.main(verbosity=2)
