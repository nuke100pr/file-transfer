"""Black-box v1 tests. Uses only Python's standard library and a built lanfile."""
import hashlib
import os
from pathlib import Path
import re
import socket
import signal
import struct
import subprocess
import tempfile
import time
import unittest

EXE = Path(os.environ.get("LANFILE", "./lanfile.exe" if os.name == "nt" else "./lanfile")).resolve()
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

    def test_stalled_peer(self):
        with connect() as peer:
            self.assertEqual(exact(peer, 1), b"\x01")
            peer.settimeout(23)
            peer.sendall(b"LNF")
            started = time.monotonic()
            self.assertEqual(peer.recv(1), b"")
            self.assertGreater(time.monotonic() - started, 12)
        (self.root / "after-timeout").touch()
        self.assertIn("Verified and saved", self.send("after-timeout"))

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

    def seed_partial(self, name, data, prefix):
        (self.root / name).write_bytes(data)
        with connect() as peer:
            self.assertEqual(request(peer, self.code, name.encode(), data), 2)
            self.assertEqual(exact(peer, 8), bytes(8))
            peer.sendall(data[:prefix])
            peer.shutdown(socket.SHUT_WR)
            self.assertEqual(peer.recv(1), b"")
        return next(p for p in self.parts.iterdir() if p.stat().st_size == prefix)

    def test_restart_and_corruption(self):
        data = os.urandom(4 * 65536 + 3)
        saved = 132911
        part = self.seed_partial("resume", data, saved)
        self.stop_receiver(self.server)
        self.start_receiver()
        log = self.send("resume")
        self.assertIn(f"Sending from byte {saved}", log)
        self.assertIn(f"Sent {len(data)-saved} bytes", log)
        self.assertEqual((self.out / "resume").read_bytes(), data)
        self.assertFalse(part.exists())
        part = self.seed_partial("broken", data, saved)
        with part.open("r+b") as f:
            f.write(bytes([data[0] ^ 255]))
        self.assertIn("Checksum failed", self.send("broken", success=False))
        self.assertFalse(part.exists())
        self.assertFalse((self.out / "broken").exists())
        self.assertIn("Sending from byte 0", self.send("broken"))
        self.assertEqual((self.out / "broken").read_bytes(), data)

    def test_source_grows_during_send(self):
        path = self.root / "growing"
        path.write_bytes(os.urandom(512 * 1024))
        p = subprocess.Popen(self.command("growing", "--limit-kib", "512"), cwd=self.root,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.addCleanup(p.kill)
        for line in p.stdout:
            if line.startswith("Sending from byte"):
                with path.open("ab") as f:
                    f.write(b"additional data")
                break
        self.assertIn("Source changed", p.communicate(timeout=4)[0])
        self.assertNotEqual(p.returncode, 0)
        self.assertFalse((self.out / "growing").exists())

    def test_changed_source(self):
        self.seed_partial("changed", b"abc", 1)
        (self.root / "changed").write_bytes(b"def")
        self.assertIn("Sending from byte 0", self.send("changed"))
        self.assertEqual((self.out / "changed").read_bytes(), b"def")

    @unittest.skipIf(os.name == "nt", "Unix link fixtures")
    def test_partial_links(self):
        part = self.seed_partial("unsafe", b"abc", 1)
        outside = self.root / "outside"
        outside.write_bytes(b"a")
        part.unlink()
        part.symlink_to(outside)
        self.send("unsafe", success=False)
        part.unlink()
        os.link(outside, part)
        self.send("unsafe", success=False)
        self.assertEqual(outside.read_bytes(), b"a")
        self.assertFalse((self.out / "unsafe").exists())

    def test_retry_after_disconnect(self):
        # Drop the first TCP connection after a short, unaligned prefix.
        self.stop_receiver(self.server)
        data = os.urandom(2 * MIB)
        (self.root / "retry").write_bytes(data)
        with socket.create_server((HOST, PORT)) as listener:
            listener.settimeout(6)
            proc = subprocess.Popen(self.command("retry"), cwd=self.root,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.addCleanup(proc.kill)
            saved = b""
            for attempt in range(2):
                with listener.accept()[0] as peer:
                    peer.settimeout(5)
                    peer.sendall(b"\x01")
                    header = exact(peer, 53)
                    self.assertEqual(header[21:], hashlib.sha256(data).digest())
                    self.assertEqual(exact(peer, header[12]), b"retry")
                    peer.sendall(struct.pack("!BQ", 2, len(saved)))
                    if not attempt:
                        saved = exact(peer, 77777)
                    else:
                        saved += exact(peer, len(data)-len(saved))
                        peer.sendall(b"\x05\x03")
            log = proc.communicate(timeout=5)[0]
        self.assertEqual(proc.returncode, 0, log)
        self.assertEqual(saved, data)
        self.assertIn("Retrying in 1 s", log)
        self.assertIn("Sending from byte 77777", log)

    def test_unreachable(self):
        self.stop_receiver(self.server)
        (self.root / "retry").touch()
        log = self.send("retry", success=False)
        self.assertEqual(re.findall(r"Retrying in (\d+) s", log), ["1", "2", "4"])
        self.assertIn("resume", log)

    def test_four_slots_and_duplicate_writer(self):
        data = os.urandom(512)
        peers = []
        for i in range(4):
            peer = connect()
            self.addCleanup(peer.close)
            peers.append(peer)
            name = f"file{i}"
            self.assertEqual(request(peer, self.code, name.encode(), data), 2)
            self.assertEqual(exact(peer, 8), bytes(8))
            peer.sendall(data[:32])
            if i == 0:
                (self.root / name).write_bytes(b"other contents")
                self.assertIn("in use", self.send(name, success=False))
        (self.root / "extra").touch()
        self.assertIn("busy", self.send("extra", success=False))
        for peer in peers:
            peer.sendall(data[32:])
        for i, peer in enumerate(peers):
            self.assertEqual(exact(peer, 1), b"\x03")
            self.assertEqual((self.out / f"file{i}").read_bytes(), data)

    def test_invalid_arguments_and_port(self):
        for value in ["0", "-1", "1e2", "+2", "2.3", "1x", "4294967296", ""]:
            self.assertIn("Invalid --limit-kib", self.send("missing", "--limit-kib",
                                                           value, success=False))
        self.assertIn("Missing", self.send("missing", success=False))
        r = subprocess.run([EXE, "receive"], cwd=self.root, capture_output=True, timeout=5)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn(b"50505", r.stderr)
        for ip, code in [("0.0.0.0", self.code), ("192.168.x", self.code), (HOST, "123")]:
            r = subprocess.run([EXE, "send", ip, code, "x"], cwd=self.root,
                               capture_output=True, timeout=5)
            self.assertNotEqual(r.returncode, 0)
            self.assertIn(b"Invalid", r.stderr)

    @unittest.skipIf(os.name == "nt", "Uses POSIX SIGINT")
    def test_pause_and_resume(self):
        data = os.urandom(2 * MIB)
        (self.root / "pause").write_bytes(data)
        p = subprocess.Popen(self.command("pause", "--limit-kib", "1024"), cwd=self.root,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.addCleanup(p.kill)
        for line in p.stdout:
            if "MiB/s" in line:
                p.send_signal(signal.SIGINT)
                break
        self.assertIn("Paused", p.communicate(timeout=4)[0])
        self.assertNotEqual(p.returncode, 0)
        self.assertFalse((self.out / "pause").exists())
        time.sleep(.1)
        offset = next(self.parts.iterdir()).stat().st_size
        self.assertTrue(.4 * len(data) <= offset <= .65 * len(data))
        log = self.send("pause")
        self.assertIn(f"Sending from byte {offset}", log)
        self.assertIn(f"Sent {len(data) - offset} bytes", log)
        self.assertEqual((self.out / "pause").read_bytes(), data)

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
