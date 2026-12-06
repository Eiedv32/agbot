# agbot

**By Arsakia Gems Team** | Creator: **GodMoor** | Copyright (c) 2026 Arsakia Gems. All rights reserved.

Small headless SA-MP 0.3.7 client. Runs on Linux, Android (Termux) and Windows, on x86, x86_64, ARM, ARM64
and RISC-V. Connects only inside a daily time window (default 00:00-10:00), reconnects by itself with
exponential backoff, uses about 1-2 MB RAM (the service is capped at 100 MB).

The log is live only: it lives in a small RAM ring and is streamed to `127.0.0.1:7788`. Nothing is written to disk.

## Get the binaries (GitHub)
1. Create a repo and upload all files of this folder (keep `.github/workflows/build.yml`).
2. Open the **Actions** tab, wait for the green build, then download the `agbot-binaries` artifact.
   For a permanent download page, tag a release: `git tag v1.0 && git push --tags` and use **Releases**.

## Setup
Copy `agbot.conf.example` to `agbot.conf`, then set server, port, username, password and `utc_offset_minutes`.

| Platform | Binary |
|---|---|
| Linux PC/server (64-bit) | `agbot-linux-x86_64` |
| Linux 32-bit PC | `agbot-linux-x86` |
| Android/Termux, Raspberry Pi 64-bit, ARM servers | `agbot-linux-aarch64` |
| Old 32-bit ARM phones / Raspberry Pi | `agbot-linux-armv7` |
| Windows 64-bit | `agbot-windows-x86_64.exe` |
| Windows 32-bit / ARM | `agbot-windows-x86.exe` / `agbot-windows-arm64.exe` |

### Linux server (service, starts at boot)
    sudo apt install -y g++ make
    sudo ./install.sh              # builds from source and installs the systemd service
    sudo nano /etc/agbot/agbot.conf
    sudo systemctl restart agbot
    /opt/agbot/agbot --watch /etc/agbot/agbot.conf     # live log

(or put a downloaded binary at `/opt/agbot/agbot` and skip the build)

### Termux (Android)
    pkg install clang make git
    make && cp agbot.conf.example agbot.conf && nano agbot.conf
    termux-wake-lock
    ./agbot -f
Use `--watch` from a second Termux session to see the live log. Use an IP address as `server`
if you use the prebuilt static binary (it cannot read DNS settings on Android; building with `make` has no such limit).

### Windows
Put `agbot.conf` next to the exe, then double-click `run-windows.bat`. Use `watch-windows.bat` for the live log.
To start with Windows, put a shortcut to `run-windows.bat` in `shell:startup`.

## Commands
    agbot [config] [-f]        run (-f also prints the log to the console)
    agbot --watch [config]     show the live log of a running agbot
    systemctl reload agbot     reload config (Linux service)

## Rules
Use it only on servers whose owner allows bots/AFK clients, and follow the server's rules.
If the server bans or rejects you, the client backs off and waits; it does not try to hide itself.
Little-endian CPUs only (all common ones).

## Credits and license
Developed by **Arsakia Gems Team**, created by **GodMoor**.
All rights reserved. You may use the program as published. You may not copy, modify, rebuild, rename or
redistribute it, or publish a new version, without written permission from the owner.
If permission is given, the Arsakia Gems Team / GodMoor credit and a link to the original project must stay visible.
See `LICENSE` for the full text. Protocol ideas build on the open SA-MP / RakNet work of others, which belongs to its own authors.
