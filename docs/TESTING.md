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
| 134,217,728 | 1 | 1.790 s | 71.52 | 2,200 | 2,084 |
| 134,217,728 | 4 | 4.352 s | 117.65 | 2,620 | 2,084 / 2,088 / 2,084 / 2,084 |
| 20,971,520 (1024 KiB/s) | 1 | 20.211 s | 0.99 | 2,200 | 2,084 |
| 4,294,967,297 | 1 | 59.436 s | 68.91 | 1,968 | 2,084 |

All seven pairs matched. The large-file SHA-256 was
`fbb82f7b353676bb562eb82157fcf0ea42c36492ca13ee56dbf82c08b6802c5c`.
The capped data phase took **20.000 s** from the offset line to the sent-byte
line, clearing the 19 s threshold. End-to-end numbers include both hashes
and process startup, excluding the independent comparison. Memory numbers
are observed process high-water RSS from Linux /proc, sampled while running.
They exclude filesystem cache and socket buffers. These single runs measure
this host only. Wi-Fi performance will vary.
