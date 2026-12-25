<p align="center">
  <img src="assets/banner.png" alt="Galberik Launcher" width="100%">
</p>

# PS5 Galberik Launcher

<p align="center">
  <img src="https://img.shields.io/badge/platform-PS5-003791?style=for-the-badge&logo=playstation&logoColor=white" alt="platform">
  <img src="https://img.shields.io/badge/firmware-13.60%20--%2014.42-2ea44f?style=for-the-badge" alt="firmware">
  <img src="https://img.shields.io/badge/type-homescreen%20launcher-orange?style=for-the-badge" alt="type">
  <a href="https://github.com/Andrew-dll/galberik-autoloader/releases/latest"><img src="https://img.shields.io/badge/download-releases-blue?style=for-the-badge" alt="download"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-green?style=for-the-badge" alt="license"></a>
</p>

Offline homescreen launcher for [Galberik Userland 2.0](https://github.com/Andrew-dll/galberik-userland-2.0).
The cached page is based on the userland page (same UI and chain scripts). On `13.60` it runs
the chain through Relapse, jailbreak, starts `elfldr` and then launches the payloads configured
in `launcher/`. On `14.00`-`14.42` it runs the WebKit userland chain.

## Download

Download `installer.elf` from the [latest release](https://github.com/Andrew-dll/galberik-autoloader/releases/latest).
Alternatively, build it yourself from source with `python tools/build.py` (see Build below).

## Requirements

- A PS5 on firmware `13.60` through `14.42`.
- Python 3 on the host.
- An LLVM `clang` with the `x86_64-sie-ps5` target (PS5 payload SDK v0.50+) to build the installer.

## Build

`tools/build.py` uses `PS5_PAYLOAD_SDK` when set, otherwise downloads the latest
[ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) release. Set `PS5_CLANG` if
`clang` is not on `PATH`.

```sh
python tools/build.py
```

Output: `build/installer.elf`.

## Launcher payloads

Put the ELF payloads in `launcher/` and pass them to the build in execution order:

```sh
python tools/build.py --klogsrv.elf -t 1 --kstuff.elf -t 1
```

`launcher/` contains `klogsrv.elf` (klogsrv v0.9 PS5) and `kstuff.elf` (kstuff-ng latest release). The published `installer.elf` release runs them in this order with a 1-second gap: `klogsrv` first, then `kstuff` after 1 second.

- `--<name>` selects `launcher/<name>`. The order of the arguments is the execution order.
- `-t <seconds>` is the wait after that payload before the next one. Use a non-negative integer; `0` runs the next payload immediately.
- Without `-t`, the wait is 1 second.
- The delay after the last payload is ignored.
- Selected ELFs are embedded in `installer.elf` and written to `/user/data/galberik/launcher/<name>` on the console.
- After the `13.60` chain starts `elfldr`, the cached app launches the payloads in order through `elfldr` on `127.0.0.1:9021`.
- Without payload arguments the build behaves as before. On `14.00`-`14.42` there is no `elfldr`, so payloads are not launched.

Example: `--elf1 -t 1 --elf2 -t 2 --elf3` runs `elf1`, waits 1 second, runs `elf2`, waits 2 seconds, then runs `elf3`.
`--klogsrv.elf -t 1 --kstuff.elf -t 1` waits 1 second between `klogsrv` and `kstuff`.

## Install once

```sh
python host.py --ip <PC_IP>
python send.py <PS5_IP> installer.elf
```

1. Set the PS5 DNS to the PC IP and open User's Guide. On `13.60` the chain runs and
   starts `elfldr` on port 9021.
2. Run `send.py` with the downloaded `installer.elf` to start the installer. It opens the
   browser, caches the page via AppCache and adds **Galberik Launcher** to the homescreen.
3. Reboot and launch **Galberik Launcher** from the homescreen.

The cached app runs offline. Rebuild and send `installer.elf` again to refresh the cache.

## Repository layout

```text
host.py                 initial LAN host + fake DNS
scripts/fakedns.py      fake DNS server
certs/localhost.pem     self-signed TLS material
assets/banner.png       Galberik Launcher banner
assets/icon0.png        app icon and notification icon
launcher/               ELF payloads to embed and launch in order
document/en/ps5/        cached page (based on galberik-userland-2.0)
document/en/ps5/src/launcher.js  ordered payload launcher
installer/main.c        installer ELF: HTTP server, AppCache install, homescreen app, notifications
installer/index.html    installer page
installer/param.json    homescreen app metadata
tools/build.py          stages page, manifest, embedded registry and builds installer.elf
send.py                 sends installer.elf to elfldr on port 9021
```

## Limitations

- The kernel exploit, jailbreak and ELF loader stages are wired for firmware `13.60` only;
  `14.00`-`14.42` run the WebKit userland chain.

## License

MIT. See [LICENSE](LICENSE) for the full text.

Attribution: if you host, mirror, redistribute, or publish this project or a derivative on a
website, repository, archive, or service, you must credit Andriushka.exe (Andrew-dll) and link
to https://github.com/Andrew-dll/galberik-userland-2.0.
