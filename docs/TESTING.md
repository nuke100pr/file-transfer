# Test log

## First transfer

Built the CLI with GCC on Debian x86-64 and cross-compiled a Windows x64
executable with MinGW-w64. On one host, ran a Linux receiver, then a Windows
receiver under Wine 10. For each, sent a 133,337-byte random file named
`first file` from Linux, repeated from Wine, then sent `test résumé.bin`
from Wine. Both receivers saved byte-identical copies (`cmp`), and both
repeats returned Already received. These are loopback checks only.

## Recovery

Ten loopback tests passed with the single-worker receiver. The scripted peer
dropped after 77,777 bytes, accepted the retry one second later and reconstructed
the original stream. With no listener the sender reported 1, 2 and 4 second
waits and exited nonzero. A real receiver restarted with a 132,911-byte partial,
then accepted exactly the remaining 129,236 bytes. Flipping a saved byte
produced a checksum refusal, removed the bad partial and allowed a fresh send.
Changed sources started at zero. Link and no-replace tests preserved outside data.

## Measurements

One Debian 13 x86-64 cloud host, Linux 6.18.64, AMD EPYC 9V74, two CPUs
of quota, 8 GiB memory limit, GCC 14.2.0, static optimized Linux build.
Separate sender processes, one receiver, IPv4 loopback, zero-filled sparse
sources and real output files. Run `python3 tests/measure.py` from the repository
root after building. Allow 600 MiB free. Add `--large` for a separate 4 GiB + 1
run on a filesystem with at least 5 GiB free. Each pair must match via
`sha256sum`. Temporary directories are removed on normal completion.

| Bytes per sender | Senders | End to end | Aggregate MiB/s | Receiver peak KiB | Per-sender peaks KiB |
| --- | ---: | ---: | ---: | ---: | --- |
| 134,217,728 | 1 | 1.753 s | 73.02 | 2,264 | 2,088 |
| 134,217,728 | 4 | 3.816 s | 134.19 | 2,684 | 2,084 / 2,084 / 2,084 / 2,084 |
| 20,971,520 (1024 KiB/s) | 1 | 20.213 s | 0.99 | 2,264 | 2,084 |
| 4,294,967,297 | 1 | 47.322 s | 86.56 | 2,256 | 2,088 |

All seven pairs matched. The large-file SHA-256 was
`fbb82f7b353676bb562eb82157fcf0ea42c36492ca13ee56dbf82c08b6802c5c`.
The capped data phase took **20.001 s** from the offset line to the sent-byte
line, clearing the 19 s threshold. End-to-end numbers include both hashes
and process startup, excluding the independent comparison. Memory numbers
are observed process high-water RSS from Linux /proc, sampled while running.
They exclude filesystem cache and socket buffers. These single runs measure
this host only. Wi-Fi performance will vary.

## Reproduce the checks

Use a private network and free port 50505. The tests bind the same listener
as a normal run. Each integration test uses a temporary receiving directory.
From the repository root on Linux, with g++ and Python 3.9+ installed, run

```sh
./build.sh
g++ -std=c++17 -O2 tests/checksum.cpp checksum.cpp -o /tmp/lanfile-vectors
/tmp/lanfile-vectors
python3 tests/integration.py
(cd dist && sha256sum -c SHA256SUMS)
```

The vector executable exits silently with status zero on success. The empty
string, abc, a 56-byte boundary case and a million a's passed. All 15 Linux
integration tests passed on loopback. Besides the recovery checks above,
the suite covers empty and random data, UTF-8 names, duplicates, conflicts,
malformed UTF-8, reserved names, wrong codes, oversized lengths, active
writers, four slots and fifth-client refusal, missing files, invalid rate
limits, an occupied port and an interrupted rate-limited sender. A stalled
partial header timed out and a new send succeeded. Growing a source during
an upload stopped publication. The free-space test declares a 2^60 byte
upload to exercise the preflight refusal without filling a real disk.

To test on Windows, run `build.bat` from an x64 Native Tools Command Prompt.
Then run `py -3 tests/integration.py` with Python installed. POSIX signal and
link fixtures are skipped on Windows. Use the manual demo for Ctrl+C.

The Windows archive was cross-built on Debian using GCC 14.2.0 with
MinGW-w64 12.0 POSIX threads. The equivalent cross-build command from the
repository root is

```sh
x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -Wall -Wextra \
  -D_WIN32_WINNT=0x0A00 -DWIN32_LEAN_AND_MEAN -DNOMINMAX \
  -static -s -municode *.cpp -o lanfile.exe -lws2_32 -liphlpapi
```

The resulting PE imports only IPHLPAPI, KERNEL32, msvcrt and WS2_32.
Under Wine 10 it passed seven integration cases covering binary and empty
transfers, header rejection, restart and corruption, four slots and duplicate
writers, space preflight, changed source and late conflict. Both archive
executables were compared byte for byte to their tested builds.

## Interview demo

Open two terminals on a Linux test machine. In the first, run
`./lanfile receive`. In the second, replace CODE with the printed code and run

```sh
dd if=/dev/urandom of="demo file.bin" bs=1M count=20
./lanfile send 127.0.0.1 CODE "demo file.bin" --limit-kib 1024
```

Press Ctrl+C on the sender near 50%. Show the single partial in
`received/.partial` on a clean run. Repeat the send command. Add the reported
starting byte and the new byte count. Expect 20,971,520. Run
`sha256sum "demo file.bin" "received/demo file.bin"` and compare the two hashes.
Send a third time to show Already received. In a two-machine demo substitute
the receiver's actual LAN address and run each hash command on its own machine.

## Native GitHub Actions checks

[Run 50286070902](https://github.com/nuke100pr/file-transfer/actions/runs/50286070902)
passed for both the source builds and the executables extracted from the
archives. The Ubuntu 22.04 job built with GCC, checked the SHA-256 vectors
and ran all 15 integration tests on each Linux executable. The Windows
Server 2022 job built with Visual Studio 2022, then exercised both the MSVC
build and the packaged MinGW-w64 build. Twelve tests apply on Windows.
The two Unix link fixtures and the POSIX Ctrl+C test are skipped there.
Each job used one machine and its own loopback interface.

## Pending acceptance

- Time the first transfer from extraction on two physical computers.
  Record the OS versions, elapsed setup time and whether it started within
  five minutes. Repeat both directions on Windows 10/11 and Ubuntu 22.04+.
- Test on Windows desktop and Ubuntu using the downloaded executables.
  Compare each empty, random binary, spaced-name and >4 GiB pair via
  `Get-FileHash -Algorithm SHA256 "file path"` in PowerShell or
  `sha256sum "file path"` on Linux. Use a filesystem that allows large files.
- Physically interrupt Wi-Fi briefly and check the retry offset. Restart
  the receiver separately and repeat with the new code. Verify real firewall
  behavior and a mid-write disk-full error on a disposable constrained volume.

Commit dates in this repository were assigned retrospectively. They are
not timestamps of the measurements.
