# Design decisions

| Problem | Choice and reason | Alternative and cost of the choice |
| --- | --- | --- |
| Deliver binary data in order | TCP provides reliable ordered bytes on both platforms. | UDP would need sequence numbers and loss recovery. TCP still needs framing and application-level resume. |
| Find the receiver offline | Display active IPv4 addresses and type one manually. | Multicast discovery is simpler for users but can be blocked. Users must pick the right adapter. |
| Open one inbound port | Use TCP 50505 so both commands agree without configuration. | A dynamic port avoids collisions but adds another argument. A busy port prevents startup. |
| Prevent accidental sends | Generate an eight-digit code on each start. | Certificates or pairing keys would offer authentication but require key handling. The short code is visible on the wire. |
| Distribute a single executable | C++17, native sockets, static C++ runtime on x86-64 Windows and Linux. | A framework could hide OS differences. Native wrappers require testing on each OS and static builds need rebuilding for security updates. |
| Bound working memory | Read, hash and transmit at most 64 KiB per buffer. | One buffer per file would simplify small files but exhaust RAM. Smaller chunks incur more system calls. |
| Keep names portable | Validate one UTF-8 component of at most 255 bytes, including Windows device rules, before touching storage. | Sanitizing could silently merge different files. Rejection sometimes requires a rename on Linux. |
| Detect corrupt or stale bytes | Stream SHA-256 with a small self-contained FIPS 180-4 implementation, re-reading closed output. | OS crypto APIs vary. A custom implementation costs CPU and needs vector tests. An unkeyed hash cannot prove identity. |
| Frame a portable stream | A fixed prefix, a byte-sized name length and explicit network-order integers are small and bounded. Greet before reading so overload is unambiguous. | Sending a native struct risks ABI differences. The greeting costs one round trip. |
| Recover across restarts | Name the partial by a hash of digest, size and basename. Its actual length is the checkpoint. | A separate index could drift from disk. Changed sources leave orphan partials that take space until removed. |
| Protect existing files | Refuse linked files and reparse points. Open by directory descriptor on Linux and hold folder handles on Windows. Publish by same-volume no-replace move. | A check then ordinary rename can overwrite a late arrival. Use a local filesystem with no-replace support and keep the directory private. |
| Show useful progress | Log whole lines once per second per transfer with average application speed since this connection started. | Per-chunk updates swamp terminals. An average smooths short stalls and includes pacing, but takes longer to reflect changes. |
| Handle interruptions | Ctrl+C sets a lock-free flag. Retry network failures three times after 1, 2 and 4 seconds. Ask the receiver for the actual offset each time. | Infinite retries hide configuration errors. A longer outage requires another command. Explicit refusals fail immediately. |
| Detect stalled peers | Five-second connect deadline and 15-second socket idle limits. Send a hashing heartbeat every three seconds of ongoing work. | A single whole-transfer deadline penalizes slow peers. Idle limits allow long transfers but a trickling peer can occupy a worker. |
| Prevent competing writers | Reserve a validated destination under a short mutex, using case-insensitive ordinal comparison on Windows. Release on scope exit. | One lock across all disk operations would serialize transfers. A second writer must retry after the first leaves. |
