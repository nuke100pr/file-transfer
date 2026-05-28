# LanFile

Send one file between two computers on a **trusted private network**. Only
the receiving computer needs an inbound connection. The code and file travel
in plain text. Keep confidential files off this connection.

## Two-computer quick start

1. Download the archive for each computer and extract it into a writable
   folder. Open a terminal there. No installation or administrator rights
   are needed to run LanFile.

   | x86-64 target | Download | Test coverage |
   | --- | --- | --- |
   | Ubuntu 22.04 or newer | [Linux executable](https://github.com/nuke100pr/file-transfer/raw/refs/heads/main/dist/lanfile-linux-x86_64.tar.gz) | Ubuntu 22.04 and Debian 13 loopback |
   | Windows 10 or 11 | [Windows executable](https://github.com/nuke100pr/file-transfer/raw/refs/heads/main/dist/lanfile-windows-x86_64.zip) | Windows Server 2022 and Wine 10 loopback |

2. On the **receiver**, run the command for your system.

   | Windows PowerShell | Linux terminal |
   | --- | --- |
   | `.\lanfile.exe receive` | `./lanfile receive` |

   Pick the Wi-Fi or Ethernet adapter on the network you share. Send its
   printed address and eight-digit code privately to the sender.

3. On the **sender**, substitute the receiver's address and code and your
   file path in one of these examples. Keep the file unchanged until done.

   ```powershell
   .\lanfile.exe send 192.168.1.23 48291375 "C:\My Projects\project.zip"
   ```

   ```sh
   ./lanfile send 192.168.1.23 48291375 "./My Projects/project.zip"
   ```

4. Wait for **Verified and saved** or **Already received**. Look in
   `received` under the receiver's working directory. The receiver stays
   open for more uploads until you press Ctrl+C.

**Validation status** — [Native CI passed](https://github.com/nuke100pr/file-transfer/actions/runs/50286070902)
for source builds and both packaged executables. Physical LAN transfers
between Windows 10/11 and Ubuntu, and the five-minute setup trial, remain
pending. See [testing and measurements](docs/TESTING.md) and
[archive checksums](dist/SHA256SUMS).

## Example run

Receiver on Windows

```text
Listening on TCP port 50505
Session code 48291375
Saving files in C:\LanFile\received
Share the command for your private network with the sender
Wi-Fi (192.168.1.23)
.\lanfile.exe send 192.168.1.23 48291375 "project.zip"
Ready for transfers. Press Ctrl+C to stop.
```

Sender resuming after a pause, with intermediate lines omitted

```text
Preparing project.zip
Sending from byte 83886080
project.zip: Sending 64% | 134217728 of 209715200 bytes | 8.20 MiB/s
project.zip: Sending 100% | 209715200 of 209715200 bytes | 8.18 MiB/s
Sent 125829120 bytes this connection
Waiting for receiver verification
Verified and saved on receiver as project.zip
```

## Transfer controls

- Press **Ctrl+C on the sender** to pause. Run the same command again.
  If the receiver restarted, use the new code and keep the same receiving
  directory. Preparation hashes the whole source again.
- Append `--limit-kib 1024` to cap one sender at about 1 MiB/s. Omit the
  flag for unlimited speed. The value must be an integer from 1 to 4294967295.
- Send up to four files at once using four terminals. The receiver allows
  one writer per name. A fifth connection gets a busy reply.
- Empty files, binary files, spaces, UTF-8 names and files over 4 GiB are
  supported. Only the basename crosses the wire. Existing files stay intact.
- TCP handles ordering. After network loss the sender tries again after
  1, 2 and 4 seconds. Each attempt gets the saved byte count from the receiver.
- A 64 KiB buffer keeps memory bounded. Finished data moves from
  `received/.partial` to the final name only after a SHA-256 check.

## Troubleshooting

| Symptom | What to do |
| --- | --- |
| No connection or timeout | Keep `receive` open. Check both computers are on the same private network, use the correct adapter and avoid guest Wi-Fi with client isolation. |
| Firewall prompt | On Windows allow LanFile on **Private** networks only. On Ubuntu ask the administrator to allow inbound TCP 50505 from the sender's private IP only. Leave the firewall on. No router forwarding is needed. |
| Port unavailable | Close another receiver or program using TCP 50505, then restart. |
| Wrong code | Copy all eight digits from the current receiver, including leading zeros. |
| Busy or in use | Wait for an active transfer to finish. |
| Missing, unsafe or conflicting file | Check quotes and path. Rename the source to a short, portable name. A different file already at the destination is never replaced. |
| Disk error | Free space and check write permissions. Use a private local directory without links. Stop the receiver before removing unwanted partials. Removing one loses that transfer's progress. |
| Checksum failed | The receiver discards the bad partial. Keep the source unchanged and run the command again. |

## Limits and security

The listener binds all IPv4 interfaces. The session code reduces accidental
uploads. Anyone who sees it can send files during that session. SHA-256
checks integrity without authenticating the sender. Use a private local
folder and avoid links, shared write access and public networks. Do not open
unexpected files. LanFile provides no encryption, discovery, folder sync,
accounts, background service or internet relay. Filenames must fit the
[portable name rules](docs/PROTOCOL.md) and the host's path length limits.
Abandoned partials persist until removed. A successful close and rename
does not guarantee survival of a power failure.

## Build from source

Only developers need a compiler. Use an x86-64 system and run one command
from the checkout.

- **Ubuntu** with g++ and standard development libraries — `./build.sh`
- **Windows** with MSVC C++17 and the Windows SDK — `build.bat` in the
  x64 Native Tools Command Prompt for Visual Studio.

The output is `lanfile` or `lanfile.exe`. Both builds use native sockets and
the C++ standard library. The optional integration tests use Python 3.

## Explore the code

- [Code walkthrough](docs/CODE_WALKTHROUGH.md) follows a 200 MiB upload through the threads and functions.
- [Design decisions](docs/DESIGN.md) records choices, alternatives and trade-offs.
- [Wire protocol](docs/PROTOCOL.md) gives byte offsets, statuses and worked exchanges.
- [Testing](docs/TESTING.md) includes commands, measured results and a short demo.
