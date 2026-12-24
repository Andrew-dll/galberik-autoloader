#!/usr/bin/env python3
import hashlib
import os
import re
import shutil
import subprocess
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
DIST = BUILD / "dist"
GEN = BUILD / "gen"
SDK_URL = "https://github.com/ps5-payload-dev/sdk/releases/latest/download/ps5-payload-sdk.zip"


def dist_files():
    return [("/" + p.relative_to(DIST).as_posix(), p.read_bytes()) for p in sorted(DIST.rglob("*")) if p.is_file()]


def stage_page():
    if DIST.exists():
        shutil.rmtree(DIST)
    shutil.copytree(ROOT / "document/en/ps5", DIST / "app")
    shutil.copy2(ROOT / "installer/index.html", DIST / "index.html")
    entries = dist_files()
    digest = hashlib.sha1(b"".join(data for _, data in entries)).hexdigest()
    manifest = (
        "CACHE MANIFEST\n"
        f"# {digest}\n"
        "CACHE:\n" + "\n".join(path for path, _ in entries) + "\n"
        "NETWORK:\n*\n"
        "FALLBACK:\n/ /index.html\n"
    )
    (DIST / "cache.appcache").write_text(manifest, encoding="utf-8", newline="\n")


def write_registry():
    GEN.mkdir(parents=True, exist_ok=True)
    param = (ROOT / "installer/param.json").read_bytes()
    icon = (ROOT / "assets/icon0.png").read_bytes()
    tag = hashlib.sha1(param + icon).hexdigest()[:16]
    files = dist_files() + [("param.json", param), ("icon0.png", icon)]
    lines = [
        "typedef struct { const char *path; const unsigned char *data; unsigned int size; } File;",
        f'#define ASSET_TAG "{tag}"',
    ]
    entries = []
    for index, (path, data) in enumerate(files):
        name = f"file_{index}"
        lines += [
            f"static const unsigned char {name}[{len(data)}] = {{",
            *("  " + ",".join(f"0x{b:02x}" for b in data[o:o + 24]) + "," for o in range(0, len(data), 24)),
            "};",
        ]
        entries.append(f'  {{"{path}", {name}, {len(data)}}},')
    lines += [
        "static const File files[] = {",
        *entries,
        "};",
        "#define FILE_COUNT (sizeof(files) / sizeof(files[0]))",
    ]
    (GEN / "registry.h").write_text("\n".join(lines) + "\n", encoding="utf-8")


def sdk_path():
    env = os.environ.get("PS5_PAYLOAD_SDK")
    if env:
        return Path(env)
    sdk = BUILD / "sdk/ps5-payload-sdk"
    if not (sdk / "target").is_dir():
        archive = BUILD / "sdk.zip"
        BUILD.mkdir(parents=True, exist_ok=True)
        print("downloading ps5-payload-sdk")
        urllib.request.urlretrieve(SDK_URL, archive)
        with zipfile.ZipFile(archive) as z:
            z.extractall(BUILD / "sdk")
        archive.unlink()
    return sdk


def build_elf():
    sdk = sdk_path()
    clang = os.environ.get("PS5_CLANG") or shutil.which("clang")
    if not clang:
        raise SystemExit("clang not found (set PS5_CLANG)")
    version = subprocess.run([clang, "--version"], capture_output=True, text=True).stdout
    major = int(re.search(r"version (\d+)", version).group(1))
    env = dict(os.environ)
    dirs = [Path(clang).parent, sdk / "win"]
    env["PATH"] = ";".join(str(d) for d in dirs) + ";" + env.get("PATH", "")
    cmd = [
        clang, "--start-no-unused-arguments", "-target", "x86_64-sie-ps5",
        "-fvisibility-nodllstorageclass=default", "-isysroot", str(sdk),
        "-isystem", str(sdk / "target/include"),
        "-L", str(sdk / "target/lib"), "-L", str(sdk / "target/user/homebrew/lib"),
        "-fno-stack-protector", "-fno-plt", "-femulated-tls", "-lc",
        "--end-no-unused-arguments",
        "-Wall", "-O2", "-I", str(GEN), "-o", str(BUILD / "installer.elf"), str(ROOT / "installer/main.c"),
        "--start-no-unused-arguments", "--sysroot", str(sdk),
    ]
    if major < 20:
        cmd.append(str(sdk / "target/lib/crt1.o"))
    cmd += [
        "-lkernel_web", "-lSceLibcInternal", "-lSceNet", "-lSceNetCtl",
        "-lSceAppInstUtil", "-lSceSystemService", "-lSceUserService",
        "-lSceNotification", "-lpthread",
        "--end-no-unused-arguments",
    ]
    subprocess.run(cmd, env=env, check=True)


def main():
    stage_page()
    write_registry()
    build_elf()
    print(BUILD / "installer.elf")


if __name__ == "__main__":
    main()
