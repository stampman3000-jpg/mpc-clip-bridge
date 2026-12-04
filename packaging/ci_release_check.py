"""Check both Clip Bridge catalogue zips before artifact upload."""

import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile


sys.path.insert(0, str(Path(os.environ["OPEN_MPC"]) / "tools"))
from catalog_check import arch_ok, check, max_glibc


def check_package(arch, glibc_limit, version):
    top = f"MPC-Clip-Bridge-{version}"
    path = Path("dist") / f"{top}-mpc-{arch}.zip"
    if not path.is_file():
        raise SystemExit(f"Missing package {path}")
    errors, warnings, release = check(
        path, catalog=True, expect_id="clip-bridge",
        expect_repo="stampman3000-jpg/mpc-clip-bridge",
    )
    for warning in warnings:
        print(f"{path.name}: warning: {warning}")
    if errors:
        raise SystemExit(f"{path.name}: " + "\n".join(errors))
    manifest = release["manifest"]
    if (manifest["layout"], manifest["version"], manifest["arch"]) != ("addin", version, arch):
        raise SystemExit(f"{path.name}: expected an {arch} addin at version {version}")

    with zipfile.ZipFile(path) as archive, tempfile.TemporaryDirectory() as temp:
        archive.read(f"{top}/LICENSE")
        for name in ("mpc_clip_bridge.so", "mpc-clip-ctl"):
            binary = Path(temp) / name
            data = archive.read(f"{top}/{name}")
            if not arch_ok(data, arch):
                raise SystemExit(f"{path.name}: {name} is not {arch} ELF")
            binary.write_bytes(data)
            needed = max_glibc(binary)
            if needed and tuple(map(int, needed.split("."))) > glibc_limit:
                raise SystemExit(f"{path.name}: {name} needs GLIBC {needed}, limit is {'.'.join(map(str, glibc_limit))}")
        symbols = subprocess.check_output(
            ["nm", "-D", "--defined-only", str(Path(temp) / "mpc_clip_bridge.so")],
            text=True,
        )
        if symbols.strip():
            raise SystemExit(f"{path.name}: library exports dynamic symbols\n{symbols}")
    print(f"OK: {path.name}")


def warn_about_doc_versions(version):
    pattern = re.compile(r"(?:MPC-Clip-Bridge-|stampman3000-jpg/mpc-clip-bridge/releases/(?:tag|download)/v)"
                         r"(\d+\.\d+\.\d+)(?=-mpc\b|[ /)\]]|$)", re.IGNORECASE)
    for doc in (Path("README.md"), Path("INSTALL.md"), *sorted(Path("docs").rglob("*.md"))):
        if not doc.is_file():
            continue
        for line, text in enumerate(doc.read_text(encoding="utf-8").splitlines(), 1):
            for old_version in sorted(set(pattern.findall(text)) - {version}):
                print(f"::warning file={doc},line={line}::Clip Bridge documentation names {old_version}, current release is {version}")


if __name__ == "__main__":
    version = json.loads(Path("tested.json").read_text(encoding="utf-8"))[0]["version"]
    check_package("armv7", (2, 31), version)
    check_package("aarch64", (2, 39), version)
    warn_about_doc_versions(version)
