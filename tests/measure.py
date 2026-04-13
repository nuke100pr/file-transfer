"""Optional Linux loopback measurements with /proc RSS and independent sha256sum."""
from pathlib import Path
import re
from subprocess import Popen, PIPE, check_output
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import sys

EXE = Path("./lanfile").resolve()
MIB = 1024 * 1024


def peak(process):
    try:
        status = Path(f"/proc/{process.pid}/status").read_text()
        match = re.search(r"VmHWM:\s+(\d+)", status)
        return int(match[1]) if match else 0
    except (FileNotFoundError, ProcessLookupError):
        return 0


def run(size, count=1, limit=None):
    print(f"{count} x {size} bytes, limit {limit} KiB/s", flush=True)
    with TemporaryDirectory(dir=".") as temp:
        root = Path(temp).resolve()
        files = [root / f"data {i}.bin" for i in range(count)]
        for file in files:
            with file.open("wb") as output:
                output.truncate(size)
        with (root / "server.log").open("w+") as log:
            server = Popen([EXE, "receive"], cwd=root, stdout=log)
            senders = []
            try:
                for _ in range(250):
                    text = (root / "server.log").read_text()
                    if "Ready" in text:
                        break
                    if server.poll() is not None:
                        raise RuntimeError("Server exited")
                    sleep(.02)
                code = re.search(r"Session code (\d+)", text)[1]
                options = ["--limit-kib", str(limit)] if limit else []
                start = monotonic()
                for file in files:
                    senders.append(Popen([EXE, "send", "127.0.0.1", code, file, *options],
                                         text=True, stdout=PIPE))
                peaks = [0] * count
                if limit:
                    data_start = None
                    for line in senders[0].stdout:
                        peaks[0] = max(peaks[0], peak(senders[0]))
                        if line.startswith("Sending from byte"):
                            data_start = monotonic()
                        elif line.startswith("Sent "):
                            seconds = monotonic() - data_start
                            print(f"Data phase {seconds:.3f} s", flush=True)
                            assert seconds >= 19
                            break
                    else:
                        raise RuntimeError("Data phase did not complete")
                while any(p.poll() is None for p in senders):
                    for i, p in enumerate(senders):
                        peaks[i] = max(peaks[i], peak(p))
                    sleep(.01)
                elapsed = monotonic() - start
                for sender in senders:
                    output = sender.communicate()[0]
                    assert sender.returncode == 0 and "Verified and saved" in output, output
                    if not limit:
                        print(output.splitlines()[-4])
                print(f"Elapsed {elapsed:.3f}s, {size*count/elapsed/MIB:.2f} MiB/s end to end, "
                      f"peak KiB receiver {peak(server)}, senders {peaks}", flush=True)
            finally:
                for sender in senders:
                    if sender.poll() is None:
                        sender.kill()
                        sender.wait()
                server.terminate()
                server.wait()
        for file in files:
            sums = check_output(["sha256sum", file, root / "received" / file.name]).splitlines()
            assert sums[0].split()[0] == sums[1].split()[0]
        print("sha256sum matched:", sums[0].split()[0].decode(), flush=True)


if __name__ == "__main__":
    if "--large" in sys.argv:
        run(4096 * MIB + 1)
    else:
        run(128 * MIB)
        run(128 * MIB, 4)
        run(20 * MIB, limit=1024)
