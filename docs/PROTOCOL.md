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
