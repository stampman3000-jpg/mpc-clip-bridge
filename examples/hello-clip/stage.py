#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Stage the built VST2 folders for copying to an MPC drive."""

import argparse
import json
import shutil
from pathlib import Path


def stage(here, config, arch):
    build = here / "build"
    folder = f"{config['vendor']} - VST - {config['name']}"
    library = build / config["so"] if arch == "armv7" else build / arch / config["so"]
    skin = build / "skin" / folder
    if not library.is_file() or not skin.is_dir():
        raise SystemExit(f"Build Hello Clip for {arch} with Open MPC build_port.sh first.")

    destination = build / "install" / arch / folder
    shutil.copytree(skin, destination, dirs_exist_ok=True)
    shutil.copy2(library, destination)
    file_key = "file32" if arch == "armv7" else "file64"
    uid = int.from_bytes(config["uid"].encode("ascii"), "big")
    metadata = {
        "format": "vst2",
        "name": config["name"],
        "manufacturer": config["vendor"],
        "uid": f"0x{uid:08x}",
        "kind": "effect",
        "category": "Effect",
        "numInputs": 2,
        "numOutputs": 2,
        "version": "1.0.0",
        file_key: config["so"],
    }
    (destination / "plugin.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arch", nargs="?", default="all", choices=("armv7", "aarch64", "all"))
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    config = json.loads((here / "vst.json").read_text())
    for arch in config["targets"] if args.arch == "all" else (args.arch,):
        stage(here, config, arch)
