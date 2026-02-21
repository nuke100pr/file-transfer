# Test log

## First transfer

Built the CLI with GCC on Debian x86-64 and cross-compiled a Windows x64
executable with MinGW-w64. On one host, ran a Linux receiver, then a Windows
receiver under Wine 10. For each, sent a 133,337-byte random file named
`first file` from Linux, repeated from Wine, then sent `test résumé.bin`
from Wine. Both receivers saved byte-identical copies (`cmp`), and both
repeats returned Already received. These are loopback checks only.
