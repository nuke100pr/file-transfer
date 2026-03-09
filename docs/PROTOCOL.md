# LanFile wire format v1

TCP over IPv4, port 50505. One file per connection. No text delimiters,
struct padding or terminating NULs. Integers are unsigned and big endian.

The receiver sends 1 to admit a sender or 10 to refuse it. The admitted sender
writes the following 53-byte prefix followed immediately by the name.

| Offset | Bytes | Field |
| --- | --- | --- |
| 0 | 4 | ASCII `LNF1` |
| 4 | 8 | Session code as ASCII decimal digits, including leading zeros |
| 12 | 1 | N, basename byte length (1–255) |
| 13 | 8 | File size in bytes, at most 2^61 − 1 (SHA-256 bit-length limit) |
| 21 | 32 | Raw SHA-256 digest of the whole source |
| 53 | N | UTF-8 basename |

A name must be one valid component. Reject C0/C1 controls, DEL, malformed UTF-8,
`< > : " / \ | ? *`, trailing space or dot, .partial (case insensitive),
and Windows device stems including extensions (CON, PRN, AUX, NUL, CONIN$,
CONOUT$, COM/LPT with one digit including superscripts 1–3).

Every response is one byte. Only 2 has a payload.

| Decimal | Meaning |
| --- | --- |
| 1 | Hello, send header |
| 2 | Ready, followed by an 8-byte saved offset in [0, size] |
| 3 | Verified and published |
| 4 | Already received and verified |
| 5 | Still hashing, wait for another response |
| 10 | All workers busy |
| 11 | Bad version or size |
| 12 | Wrong session code |
| 13 | Unsafe filename |
| 14 | Destination conflict |
| 15 | Writer already active |
| 16 | Disk, permission or unsafe storage error |
| 17 | Digest mismatch, start over |

After 2 send exactly size minus offset raw bytes. There is no chunk framing.
The receiver verifies even a zero-byte remainder. Only 3 after the body or
4 in place of 2 means success. Errors and unexpected replies end the exchange.

## Timing and recovery

Connect timeout 5 seconds. Individual socket reads/writes time out after 15
seconds of inactivity. While hashing an existing or received file, send 5
after each three seconds of work (checked per 64 KiB block). Each pulse
restarts the sender's read wait. There is no overall file deadline.
Retry transport failures after 1, 2, then 4 seconds using the original header.
Each new connection negotiates its own offset. An interrupted final acknowledgment
can therefore be recovered via 4. A receiver restart requires a new session code.

## Examples

Fresh transfer of `a.txt`, containing the three bytes `abc`, code 48291375.
Hex below is grouped by field.

```text
R -> S  01
S -> R  4c4e4631 3438323931333735 05 0000000000000003
        ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
        612e747874
R -> S  02 0000000000000000
S -> R  616263
R -> S  03
```

If the same transfer previously stopped after `ab`, the greeting and header
are identical. The receiver responds `02 0000000000000002`, the sender writes
`63`, and the receiver verifies all three bytes before replying `03`.
For 80 MiB saved out of 200 MiB the offset is `0000000005000000` and
125,829,120 bytes remain.
