#!/usr/bin/env python3
"""Installeert alles binnen deze map (.tools) en bouwt de firmware voor de simulator. Opnieuw starten mag altijd."""
import hashlib, io, json, os, platform, subprocess, sys, tarfile, urllib.request
from pathlib import Path

from tools.make_assets import make

ROOT = Path(__file__).resolve().parent
TOOLS = ROOT / ".tools"
BREW = Path("/opt/homebrew/opt")
QEMU_URL = ("https://github.com/espressif/qemu/releases/download/esp-develop-9.2.2-20261109/"
            "qemu-xtensa-softmmu-esp_develop_9.2.2_20261109-aarch64-apple-darwin.tar.xz")
QEMU_SHA = "35d0b68908c90697f997543e0c604d4462b46abff7c4bcb07ba513dcc300c792"
LIBS = {"libgcrypt.20.dylib": "libgcrypt", "libgpg-error.0.dylib": "libgpg-error",
        "libSDL2-2.0.0.dylib": "sdl2", "libintl.8.dylib": "gettext"}


def download(url, sha, headers={}):
    print("  downloaden:", url.split("/")[-1][:80], flush=True)
    data = urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=120).read()
    if hashlib.sha256(data).hexdigest() != sha:
        sys.exit("Checksum klopt niet, gestopt: " + url)
    return tarfile.open(fileobj=io.BytesIO(data))


def qemu():
    if not (TOOLS / "qemu/bin/qemu-system-xtensa").exists():
        download(QEMU_URL, QEMU_SHA).extractall(TOOLS, filter="data")
    libs = TOOLS / "lib"
    libs.mkdir(exist_ok=True)
    for name, formula in LIBS.items():
        target = libs / name
        if target.exists():
            continue
        target.unlink(missing_ok=True)
        installed = BREW / formula / "lib" / name
        if installed.exists():
            target.symlink_to(installed)
        elif formula in ("libgcrypt", "libgpg-error"):          # Niet in Homebrew: alleen in deze map zetten
            info = json.load(urllib.request.urlopen(f"https://formulae.brew.sh/api/formula/{formula}.json", timeout=30))
            files = info["bottle"]["stable"]["files"]
            bottle = files[next(k for k in files if k.startswith("arm64") and "linux" not in k)]
            tar = download(bottle["url"], bottle["sha256"], {"Authorization": "Bearer QQ=="})
            member = next(m for m in tar.getmembers() if m.name.endswith("/lib/" + name))
            target.write_bytes(tar.extractfile(member).read())
        else:
            sys.exit(f"{name} ontbreekt. Installeer die met: brew install {formula}")
    subprocess.run([TOOLS / "qemu/bin/qemu-system-xtensa", "--version"], check=True, stdout=subprocess.DEVNULL,
                   env={**os.environ, "DYLD_LIBRARY_PATH": str(libs)})


def firmware():
    firmware_dir = ROOT / "../Arduino/TEF6686_ESP32"
    if not (firmware_dir / "TEF6686_ESP32.ino").exists():
        sys.exit("De firmware hoort in ../Arduino/TEF6686_ESP32 te staan.")
    make(firmware_dir, ROOT / "public/display-assets.js")
    python = TOOLS / "venv/bin/python"
    if not (TOOLS / "venv/bin/pio").exists():
        subprocess.run([sys.executable, "-m", "venv", TOOLS / "venv"], check=True)
        subprocess.run([python, "-m", "pip", "-q", "install", "platformio==6.2.0"], check=True)
    env = {**os.environ, "PLATFORMIO_CORE_DIR": str(TOOLS / "platformio")}
    subprocess.run([python, "-m", "platformio", "run", "-s", "-d", ROOT, "-e", "sim"], check=True, env=env)
    build = ROOT / ".pio/build/sim"
    subprocess.run([python, TOOLS / "platformio/packages/tool-esptoolpy/esptool.py", "--chip", "esp32", "merge_bin",
                    "--fill-flash-size", "4MB", "--flash_mode", "dio", "--flash_freq", "40m", "-o", ROOT / "flash.bin",
                    "0x1000", build / "bootloader.bin", "0x8000", build / "partitions.bin",
                    "0x10000", build / "firmware.bin"], check=True, stdout=subprocess.DEVNULL)


if __name__ == "__main__":
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        sys.exit("Dit script is gemaakt voor een Mac met Apple-chip.")
    TOOLS.mkdir(exist_ok=True)
    print("1/2 emulator"); qemu()
    print("2/2 firmware bouwen (de eerste keer duurt dat enkele minuten)", flush=True); firmware()
    print("Klaar. Start met: node server.mjs")
