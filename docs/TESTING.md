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
