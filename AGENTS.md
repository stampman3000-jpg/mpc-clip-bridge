# MPC Clip Bridge

The addin serves `/run/mpc-ext.sock` so clients such as TrackBoy and Groover can work with native MPC clips. It supports matching MPC OS 3.10.1.12 profiles for Gen1 and Gen2. Keep the exact architecture, GNU Build ID and hook checks in `src/profiles.h` and `src/profiles.c`. Record hardware results for each architecture in `tested.json`. [Profile notes](docs/PORTING.md)

## Build and test

Run the host protocol and profile tests, then cross-build with local Docker.

```sh
cc -std=gnu11 -O2 -Wall -Wextra -Werror -o /tmp/test_proto test/test_proto.c src/proto.c && /tmp/test_proto
cc -std=gnu11 -O2 -Wall -Wextra -Werror -o /tmp/test_profiles test/test_profiles.c src/profiles.c && /tmp/test_profiles
./build_armhf.sh
./build_aarch64.sh
```

The builds write `mpc_clip_bridge.so` and `mpc-clip-ctl` under `build/` and `build/aarch64/`. See the scripts for compiler flags and glibc targets.

## Package and release

- Set `OPEN_MPC` to an Open MPC checkout and run `./packaging/package_release.sh X.Y.Z` after both builds. It writes two catalogue addin zips in `dist/`. Run `python3 test/test_packaging.py` with the two zip paths, then `tools/catalog_check.py --catalog` from the Open MPC checkout on each archive. [Build and test commands](README.md#build--test) · [Open MPC addin guide](https://github.com/open-mpc/mpc-vst-plugins/blob/main/docs/ADDINS.md)
- Clip Bridge is a background addin with Developer Mode SSH install and uninstall scripts. The Sounds-tab tile check and folder-only SDK deploy zips apply to client VST plugins.
- Catalogue releases require public source, documented build flags, a tag on the build commit and both architectures. Keep published archives intact and release any fix under a new version.
- Ask Johnny before MPC access, deployment, pushes, remote changes, tags, releases, PRs or other public actions. Save the MPC project before an approved device test. The kill switches are `MPC_CLIP_BRIDGE_DISABLE=1` and `/data/mpc-addins/clip-bridge/disabled`. [Install and revert](README.md#install)

Commit as `Stampman3000 <stampman3000@gmail.com>`. Keep `build/`, `dist/`, binaries, zips, MPC app and firmware bytes, dumps, signing salts, checksum-tool output and private details out of git. Leave the lab checkout's `drumgrid/` tree untouched.
