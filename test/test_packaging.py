#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Check both release zips and exercise install.sh's architecture preflight offline."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import ZipFile


def stage_preflight(archive, arch, folder):
    top = archive.name.removesuffix(f"-mpc-{arch}.zip")
    licence = Path(__file__).resolve().parents[1] / "LICENSE"
    folder.mkdir()
    with ZipFile(archive) as package:
        if package.read(f"{top}/LICENSE") != licence.read_bytes():
            raise SystemExit(f"{archive}: incorrect LICENSE")
        manifest = json.loads(package.read(f"{top}/mpc-plugin.json"))
        if manifest["arch"] != arch:
            raise SystemExit(f"{archive}: expected arch={arch}, got {manifest['arch']}")
        # Omit the shared library so matching architectures stop before any install work.
        for name in ("install.sh", "addin.manifest", "addin-lib.sh", "mpc-plugin.json"):
            (folder / name).write_bytes(package.read(f"{top}/{name}"))


def expect_error(folder, machine, expected, stubs):
    env = {
        **os.environ,
        "PATH": f"{stubs}{os.pathsep}{os.environ['PATH']}",
        "ADDIN_INSTALL_TEST": "",
        "CLIP_BRIDGE_TEST_MACHINE": machine,
    }
    result = subprocess.run(
        ["sh", "install.sh", "-n", "-t", str(stubs.parent / "clip-bridge")],
        cwd=folder, env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True,
    )
    if result.returncode != 1 or expected not in result.stderr:
        raise SystemExit(
            f"{folder.name} on {machine}: expected {expected!r}, "
            f"got exit {result.returncode}: {result.stdout}{result.stderr}"
        )


def main():
    if len(sys.argv) != 3:
        raise SystemExit(f"Usage: {sys.argv[0]} <armv7.zip> <aarch64.zip>")

    with tempfile.TemporaryDirectory(prefix="clip-bridge-preflight-") as tmp:
        work = Path(tmp)
        stubs = work / "bin"
        stubs.mkdir()
        for command, body in (
            ("id", 'printf "%s\\n" 0'),
            ("uname", 'printf "%s\\n" "$CLIP_BRIDGE_TEST_MACHINE"'),
        ):
            stub = stubs / command
            stub.write_text(f"#!/bin/sh\n{body}\n")
            stub.chmod(0o755)

        gen1 = work / "armv7"
        gen2 = work / "aarch64"
        stage_preflight(Path(sys.argv[1]), "armv7", gen1)
        stage_preflight(Path(sys.argv[2]), "aarch64", gen2)
        missing_library = "mpc_clip_bridge.so is missing next to install.sh"
        expect_error(gen1, "armv7l", missing_library, stubs)
        expect_error(gen2, "aarch64", missing_library, stubs)
        expect_error(gen1, "aarch64", "this build is for Gen1", stubs)
        expect_error(gen2, "armv7l", "this build is for Gen2", stubs)

        (gen1 / "mpc-plugin.json").unlink()
        expect_error(gen1, "armv7l", missing_library, stubs)
        expect_error(gen1, "aarch64", "this build is for Gen1", stubs)

    print("test_packaging: both licences and all six architecture checks passed")


if __name__ == "__main__":
    main()
