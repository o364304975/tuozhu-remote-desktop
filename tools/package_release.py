#!/usr/bin/env python3
"""Build the V<ver> release bundle for XIYUANBambu.

Reads FW_VERSION from include/config.h, then for each P4 variant copies the two
images PlatformIO already produced:

    firmware.bin          -> XIYUANBambu-<env>-<ver>-ota.bin
                             (app image; what HTTPUpdate writes into the idle
                             OTA slot, and what the device downloads itself)
    firmware.factory.bin  -> XIYUANBambu-<env>-<ver>-full.bin
                             (bootloader + partition table + app; the image for
                             a first USB flash on a blank board)

Writes dist/<ver>/ with a manifest.json and SHA256SUMS next to the binaries.

Usage:
    python tools/package_release.py
    python tools/package_release.py --envs ws_p4_lcd_7b_rev1_camera
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import sys

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSET_PREFIX = "XIYUANBambu"

DEFAULT_ENVS = [
    "ws_p4_lcd_7b",
    "ws_p4_lcd_7b_rev1",
    "ws_p4_lcd_7b_rev1_camera",
    "ws_p4_lcd_7b_camera",
]


def firmware_version(config_h: str) -> str:
    with open(config_h, encoding="utf-8") as fh:
        text = fh.read()
    m = re.search(r'^#define\s+FW_VERSION\s+"([^"]+)"', text, re.MULTILINE)
    if not m:
        sys.exit(f"FW_VERSION not found in {config_h}")
    return m.group(1)


def sha256(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--envs", nargs="*", default=DEFAULT_ENVS)
    ap.add_argument("--project", default=PROJECT_DIR,
                    help="PlatformIO project holding .pio/build (default: this repo)")
    ap.add_argument("--out", default=None, help="output dir (default dist/<ver>)")
    args = ap.parse_args()

    project = os.path.abspath(args.project)
    build_dir = os.path.join(project, ".pio", "build")
    version = firmware_version(os.path.join(project, "include", "config.h"))
    out_dir = args.out or os.path.join(PROJECT_DIR, "dist", version)
    os.makedirs(out_dir, exist_ok=True)

    assets, sums = [], []
    for env in args.envs:
        env_dir = os.path.join(build_dir, env)
        src_ota = os.path.join(env_dir, "firmware.bin")
        src_full = os.path.join(env_dir, "firmware.factory.bin")
        if not os.path.exists(src_ota):
            sys.exit(f"{env}: firmware.bin missing - build it first "
                     f"(pio run -e {env})")

        ota_name = f"{ASSET_PREFIX}-{env}-{version}-ota.bin"
        shutil.copy2(src_ota, os.path.join(out_dir, ota_name))
        assets.append({"board": env, "kind": "ota", "name": ota_name,
                       "size": os.path.getsize(src_ota)})

        if os.path.exists(src_full):
            full_name = f"{ASSET_PREFIX}-{env}-{version}-full.bin"
            shutil.copy2(src_full, os.path.join(out_dir, full_name))
            assets.append({"board": env, "kind": "full", "name": full_name,
                           "size": os.path.getsize(src_full)})

    for asset in assets:
        path = os.path.join(out_dir, asset["name"])
        digest = sha256(path)
        asset["sha256"] = digest
        sums.append(f"{digest}  {asset['name']}")

    manifest = {
        "project": ASSET_PREFIX,
        "version": version,
        "tag": version,
        "assets": assets,
    }
    with open(os.path.join(out_dir, "manifest.json"), "w", encoding="utf-8") as fh:
        json.dump(manifest, fh, indent=2, ensure_ascii=False)
        fh.write("\n")
    with open(os.path.join(out_dir, "SHA256SUMS"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(sums) + "\n")

    total = sum(a["size"] for a in assets)
    print(f"{version}: {len(assets)} assets, {total / 1048576:.1f} MiB -> {out_dir}")
    for asset in assets:
        print(f"  {asset['name']:<52} {asset['size']:>10,} B")


if __name__ == "__main__":
    main()
