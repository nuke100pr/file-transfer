# Trace a transfer

Consider `project.zip`, 200 MiB in a folder with spaces. The code below is
organized by what happens on the wire. See the [byte layout](PROTOCOL.md)
to follow a packet capture on a private test network.

## Receiver startup

1. In `main.cpp`, `run` initializes networking and dispatches `receive`.
   On Windows `wmain` converts wide arguments to UTF-8. The `Network` object
   owns Winsock startup and cleanup.
2. `receive` in `receiver.cpp` binds port 50505, opens the destination folders,
   generates eight random digits, starts four workers and prints a command
   for each active IPv4 adapter. It listens on **all** IPv4 interfaces.
3. The main thread calls `acceptPeer` repeatedly. `Workers::admit` moves a
   connected socket to a queue, increments the count of admitted clients
   and wakes a worker. If four clients are already admitted, the main thread
   replies busy and closes the new connection. Each worker waits on a
   condition variable between jobs and releases the queue mutex before doing I/O.

## Preparation and negotiation

1. On the sender, `run` checks the command, address, code and optional rate.
   `sendFile` in `sender.cpp` checks the path and keeps only `project.zip` for
   the wire. It records the size and modification time and opens the file
   in binary mode. `hashFile` in `checksum.cpp` reads to EOF, compressing
   64-byte SHA-256 blocks inside 64 KiB reads.
2. `upload` connects, waits for a greeting and calls `sendHeader`. Both sides
   use `network.cpp` to deal with short TCP operations. For example, a
   53-byte prefix might arrive in two reads of 20 and 33 bytes.
3. On the receiver a worker runs `handlePeer`. `readHeader` validates the
   version, size, code and UTF-8 basename before opening a destination.
   `Destination` reserves the name until `receiveFile` exits, including on
   an exception. Two workers can hash different files simultaneously.
4. An existing final file of the same length is hashed. Identical contents
   produce Already received. Anything different produces a conflict.
   Otherwise `partialName` hashes the full metadata key and `appendPart`
   opens that private file. `length` gives the resume point.

## Streaming, interruption and verification

If 80 MiB exists, the worker replies Ready with offset 83,886,080.
`seekTo` moves the sender there even though preparation read the whole file.
The loop sends 125,829,120 bytes. With a limit, `waitUntil` paces each
write against a steady clock. `Progress::update` uses the saved prefix for
percentage and only new bytes for throughput.

The worker reads at most the remaining byte count and appends each read.
A dropped connection unwinds the worker's file and name reservation.
The socket closes and that thread can take another job. The sender retries
network errors after 1, 2 and 4 seconds. The new offset always comes from
disk because bytes accepted by the sending kernel may never have arrived.
Ctrl+C on the sender sets a flag checked during preparation, streaming and
backoff. A blocking network operation can delay the pause. Repeating the
command hashes the source again. A changed digest picks a different partial.

At the declared length the receiver checks the close result, reopens the
partial and hashes the entire file. It sends a heartbeat during long hashes.
A mismatch deletes the partial. On a match `Storage::publish` moves it to
`received/project.zip` without replacing any file. Only then does the
worker acknowledge success. If this last message is lost, the sender can
reconnect and recognize the completed copy.

## Memory bound

Each transfer uses one 64 KiB data buffer. Hashing uses another 64 KiB
buffer and a fixed-size SHA-256 state. The largest header is 308 bytes.
A worker holds one file transfer at a time. The receiver never admits more
than four sockets to the worker queue and active jobs combined. File size
changes disk use and elapsed time, while these buffer sizes stay fixed.
Thread stacks, runtime overhead, socket buffers and OS cache add to actual
memory use.
