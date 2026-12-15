#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

if [ "$#" -ne 1 ]; then
    echo "Usage: OPEN_MPC=/path/to/mpc-vst-plugins $0 X.Y.Z" >&2
    exit 2
fi

root="$(cd "$(dirname "$0")/.." && pwd)"
version=$1
packager="${OPEN_MPC:?Set OPEN_MPC to an open-mpc/mpc-vst-plugins checkout}/tools/release_addin.py"
out="${OUT_DIR:-$root/dist}"
stage="$(mktemp -d "${TMPDIR:-/tmp}/clip-bridge-package.XXXXXX")"
trap 'rm -rf "$stage"' EXIT

package_arch() {
    local arch=$1 build=$2
    local src="$stage/$arch"
    mkdir "$src"
    cp "$root/packaging/addin.manifest" "$root/LICENSE" \
        "$build/mpc_clip_bridge.so" "$build/mpc-clip-ctl" "$src/"
    python3 -B "$packager" --dir "$src" --version "$version" \
        --repo stampman3000-jpg/mpc-clip-bridge --license MIT \
        --about "Native MPC clip and track editing over a local socket." \
        --requires "MPC OS 3.10.1.12 or 3.11.0.12 with a matching Clip Bridge profile and Developer Mode SSH." \
        -o "$stage/zips"
    if [ ! -f "$stage/zips/MPC-Clip-Bridge-$version-mpc-$arch.zip" ]; then
        echo "Expected a $arch build in $build" >&2
        return 1
    fi
}

package_arch armv7 "$root/build"
package_arch aarch64 "$root/build/aarch64"

mkdir -p "$out"
cp "$stage/zips/MPC-Clip-Bridge-$version-mpc-armv7.zip" \
    "$stage/zips/MPC-Clip-Bridge-$version-mpc-aarch64.zip" "$out/"
printf 'Packages written to %s\n' "$out"
