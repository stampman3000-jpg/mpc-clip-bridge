# mpc-clip-bridge

Let MPC plugins read and edit native clips through a local socket, without moving the selected track.

[![CI](https://github.com/stampman3000-jpg/mpc-clip-bridge/actions/workflows/ci.yml/badge.svg)](https://github.com/stampman3000-jpg/mpc-clip-bridge/actions/workflows/ci.yml)

The opt-in `LD_PRELOAD` addin exposes clip read and write, track metadata, loop length, clip launch, UI focus and play/stop over `/run/mpc-ext.sock`. TrackBoy, Groover and the bundled `mpc-clip-ctl` command-line tool use that socket.

> **Unofficial, experimental addin for MPC OS `3.10.1.12` and `3.11.0.12`.** Installation needs Developer Mode SSH and restarts the MPC app. **Back up your projects and SD card** before installing.

[Watch TrackBoy read and write clips through MPC Clip Bridge](https://youtu.be/pJdCz3IE0R4)

![TrackBoy's grid, an MPC Clip Bridge client](https://raw.githubusercontent.com/stampman3000-jpg/trackboy/v1.1.0/screenshots/trackboy.png)

TrackBoy is shown above. Clip Bridge runs in the background.

## Build on Clip Bridge

Give your plugin native MPC clip access with the MIT-licensed C99/C++ header. It handles the socket and the `HELLO` handshake, reads notes, and sends epoch-guarded edits. Run it on a worker and use the bridge-absent result to keep MIDI or the rest of your plugin available. [SDK header](sdk/clipbridge.h)

Build **Hello Clip** and write four notes from an MPC VST2, or run the local mock on macOS with `make -C tests`. [Ten-minute quickstart](docs/GETTING_STARTED.md) · [Example](examples/hello-clip/engine.c) · [Wire reference](docs/PROTOCOL.md)

### Compatibility and versions

- **SDK 1.0.0** follows semantic versioning independently of the addin. The SDK makes compatible additions in minor releases and compatible fixes in patch releases. Breaking changes to the public C/C++ API require a new SDK major version. Check `CLIPBRIDGE_SDK_VERSION` in the header you vendor.
- **Wire protocol 2** is the major version reported by `HELLO`. The meaning and framing of existing commands stay compatible within v2. New features can add fields, commands and advertised capabilities. Check `caps` before using an optional feature and accept extra fields you do not use. An incompatible wire change requires a new protocol major.
- **Addin 1.4.0** is the quickstart baseline and already serves protocol 2. Install the matching build for your device. [Supported builds](#supported-builds)

## Built with Clip Bridge

- **Groover** applies groove templates to MPC clips with native Undo. [Stampman3000’s Groover](https://github.com/stampman3000-jpg/groover)
- **TrackBoy** pioneered native clip editing through the bridge and switches to plain MIDI when the bridge is unavailable. [Stampman3000’s TrackBoy](https://github.com/stampman3000-jpg/trackboy)
- **mpc-vst-drumgen** writes its generated drum patterns into the selected Clip Matrix slot. Thanks to lunarscraper for building this integration. [lunarscraper’s MPC VST Drum Generator](https://github.com/lunarscraper/mpc-vst-drumgen)
- **MPC-ForceLink** edits Live III clips from its controller-driven step sequencer. Thanks to sd88me for the integration and the early Gen 2 hardware report. [sd88me’s MPC-ForceLink](https://github.com/sd88me/MPC-ForceLink)

## Safety

The addin is designed to stay inert unless the running MPC binary is one it knows:

- It arms **only** if `/proc/self/exe` is `/usr/bin/MPC`, the CPU architecture and exact 20-byte GNU Build ID match a per-build profile in `src/profiles.c`, **and** all 3 hook prologues match that profile (8 bytes on ARM32, 16 bytes on AArch64). Those checks run before any code page is modified.
- On any other firmware build, or if any prologue mismatches, the library **refuses to arm and stays completely inert**.
- Kill switches (either one is enough):
  - environment variable `MPC_CLIP_BRIDGE_DISABLE=1`
  - the file `/data/mpc-addins/clip-bridge/disabled`
- This repository contains **no firmware bytes**, MPC app binaries, dumps, or signing salts. Hook addresses and short prologue signatures in the profile table are the only binary-derived data here. See [docs/PORTING.md](docs/PORTING.md) for how new builds are added.

A one-command uninstaller is included (see [Revert / Uninstall](#revert--uninstall)).

## Supported builds

The **1.5.0** hardware log covers Gen1 **MPC One on MPC OS 3.10.1.12** (including writing two 24-bar pieces) and **MPC OS 3.11.0.12** (every optional capability). Gen2 archives are available and **Gen2 on 3.11.0.12 is experimental** (never run on hardware). The Live III observations below come from a separate source build. [Hardware test log](tested.json)

| Profile | Arch | Devices | GNU Build ID | Status |
|---|---|---|---|---|
| `gen1-3.10.1.12` | `armhf` (ELF32 ARM) | Gen 1 MPC One / Live / X / Key 61 | `851d050eb03ce0b8663aaa572b2599813cbf53d4` | Verified on Gen 1 MPC One |
| `gen2-3.10.1.12` | `aarch64` (ELF64 AArch64) | Gen 2 MPC One G2 / XL / Live III / Key 37 G2 | `8b28179d89277a5f73c30be90740766e6166b837` | **Community-tested (partial)** on MPC Live III |
| `gen1-3.11.0.12` | `armhf` (ELF32 ARM) | Gen 1 MPC One / Live / X / Key 61 | `f1ebddcaf295b437d6dfedb5789e2c2f790c40d5` | Verified on Gen 1 MPC One (1.5.0) |
| `gen2-3.11.0.12` | `aarch64` (ELF64 AArch64) | Gen 2 MPC One G2 / XL / Live III / Key 37 G2 | `8590a23511e31d5d0ba268ab0ed2a0cddbf27c44` | **Experimental, untested on hardware** (1.5.0, see below) |

The **original Force** is not a supported target. Additional Build IDs (for example Gen 2 `3.10.1.49`) can be added as data entries in `src/profiles.c` — see [docs/PORTING.md](docs/PORTING.md).

The Gen 2 community report by sd88me covers an MPC Live III running MPC OS `3.10.1.12` with the `gen2-3.10.1.12` profile. The bridge was built from `6168796` and ran alongside other `LD_PRELOAD` addins. A hardware test of the published AArch64 archives on 3.10.1.12 is pending. [sd88me's MPC-ForceLink project](https://github.com/sd88me/MPC-ForceLink)

- `HELLO`, `TRACKS` (including plugin names), `LIST`, and `READ` worked across two plugin tracks, including a track that was out of focus.
- `WRITE` and `DELETE` worked on a non-selected plugin track while another track stayed selected and notes played back. Step sequencer polling ran for hours, and the bridge loaded again after reboot.
- Gen 2 hardware checks still to run include `WRITE_BATCH`, `REPLACE`, `SET_LEN`, writes to Main (`row=0`), and non-plugin track types.

### MPC OS `3.11.0.12`

- **Supported since 1.5.0.** The 1.5.0 archives know both MPC OS `3.10.1.12` and `3.11.0.12`.
- **Gen 1 (MPC One and friends) is tested.** On a Gen 1 MPC One running MPC OS `3.11.0.12`, `hello`, `tracks`, `scenes`, `focus`, `list`, play and stop, the playhead (`pos`), `launch`, `stop` and `stop-all` all work, and TrackBoy runs on top of it.
- **Gen 2 is EXPERIMENTAL.** The `gen2-3.11.0.12` profile was mapped offline and has never run on a real Gen 2 device. If you have a Gen 2 MPC (One G2, XL, Live III, Key 37 G2) on `3.11.0.12`, please try it, especially **editing and deleting notes**, and report what happens in [GitHub issues](https://github.com/stampman3000-jpg/mpc-clip-bridge/issues). The output of `mpc-clip-ctl hello` and what you wrote or deleted are both useful. The bridge checks the firmware Build ID and the code at each hook before it patches anything, and stays inert if something does not match.
- **Rerun `install.sh` after every MPC OS update.** An update reflashes the system partition and the addin stops loading until you install it again. [Why](docs/3.11-diagnosis.md)
- **Full capability set on `3.11.0.12`.** Both `gen1-3.11.0.12` and `gen2-3.11.0.12` include the playhead (`pos`), track and scene metadata (`meta`), clip launch (`launch`), UI focus (`focus`) and play/stop (`transport`) coordinates, so `HELLO` advertises the full capability set as on `3.10.1.12`.

## Install

Choose the **1.5.0** addin archive for your generation and check that your firmware has a matching profile. These are Open MPC catalogue addin packages. [Clip Bridge catalogue page](https://open-mpc.github.io/p/clip-bridge.html) · [Clip Bridge 1.5.0](https://github.com/stampman3000-jpg/mpc-clip-bridge/releases/tag/v1.5.0) · [Installer details](docs/INSTALL-DIFF.md)

- **Gen1** uses `MPC-Clip-Bridge-1.5.0-mpc-armv7.zip`.
- **Gen2** uses `MPC-Clip-Bridge-1.5.0-mpc-aarch64.zip`.

Requires Developer Mode SSH on the MPC:

1. Unzip the release for your device and copy the folder to `/tmp/` on the MPC:
   ```sh
   scp -r MPC-Clip-Bridge-1.5.0 root@<mpc-ip>:/tmp/
   ```
2. Install on the MPC (chains into the shared `90-mpc-addins.conf` drop-in and offers to restart `acvs`):
   ```sh
   ssh -t root@<mpc-ip> "sh /tmp/MPC-Clip-Bridge-1.5.0/install.sh"
   ```
3. Verify live:
   ```sh
   ssh root@<mpc-ip> "/data/mpc-addins/clip-bridge/mpc-clip-ctl hello"
   ssh root@<mpc-ip> "/data/mpc-addins/clip-bridge/mpc-clip-ctl tracks"
   ssh root@<mpc-ip> "/data/mpc-addins/clip-bridge/mpc-clip-ctl list"
   ssh root@<mpc-ip> "/data/mpc-addins/clip-bridge/mpc-clip-ctl set-len 1 0 1920"   # set Track 2 Main loop to 8 steps
   ```

`install.sh` accepts `-y` to restart without asking, or `-n` to skip the restart.

**Run `install.sh` again after every MPC OS update.** An update replaces the system partition, so the addin stops loading until it is reinstalled. See [MPC OS `3.11.0.12`](#mpc-os-311012).

## Revert / Uninstall

```sh
ssh -t root@<mpc-ip> "sh /data/mpc-addins/clip-bridge/uninstall.sh"
```

Emergency kill switch without uninstalling:

```sh
ssh root@<mpc-ip> "touch /data/mpc-addins/clip-bridge/disabled && systemctl restart acvs"
```

## 1.5.0 — 15 Dec 2026

- **MPC OS `3.11.0.12` support.** New `gen1-3.11.0.12` and `gen2-3.11.0.12` profiles in `src/profiles.c` (Gen 1 Build ID `f1ebddca...`, Gen 2 Build ID `8590a235...`). Only `Root` moved between `3.10.1.12` and `3.11.0.12`; the clip, track and event layouts are unchanged. Details in [docs/PORTING.md](docs/PORTING.md#7-mpc-os-311012-notes).
- **Gen 1 on `3.11.0.12` is tested on an MPC One.** `hello`, `tracks`, `scenes`, `focus`, `list`, play and stop, `pos`, `launch`, `stop` and `stop-all` all work, and so does TrackBoy.
- **Gen 2 on `3.11.0.12` is experimental.** It is built and disassembly-verified but has **never run on hardware**. Gen 2 owners are invited to try it, especially editing and deleting notes, and to report results in [GitHub issues](https://github.com/stampman3000-jpg/mpc-clip-bridge/issues).
- All optional capabilities (`pos`, `meta`, `launch`, `focus`, `transport`) are mapped and disassembly-verified for both `gen1-3.11.0.12` and `gen2-3.11.0.12`, so `HELLO` advertises the full `caps=` list on `3.11.0.12`.
- **Run `install.sh` again after every MPC OS update.** [docs/3.11-diagnosis.md](docs/3.11-diagnosis.md) explains why.
- The bundled installer is refreshed to the current canonical Open MPC addin installer (it now checks free space before writing). [docs/INSTALL-DIFF.md](docs/INSTALL-DIFF.md)
- No protocol changes, and `3.10.1.12` behaviour is unchanged. Host tests now cover the new profiles. Ships as a new release beside 1.4.0.

## 1.4.0 — 5 Dec 2026

- New `mpc-clip-ctl write-notes` command: load a whole clip, or several tracks at once, from a small JSON file. It is the quick way to get a MIDI file you have converted yourself, or a pattern a script has generated, into your MPC project. See [Writing notes from JSON](#writing-notes-from-json).
- Each track's loop length is set to match what you write. The master sequence length and tempo are **not** changed, so set those on the MPC.
- The bridge itself is unchanged since 1.3.0: same hooks, same protocol, same `HELLO` caps. Only the `mpc-clip-ctl` command-line tool gained a command.
- Gen 1 (`armv7`) is verified on an MPC One running firmware 3.10.1.12: a converted 24-bar MIDI file (four tracks) and an original 24-bar piece were written and read back, with the note counts matching. Gen 2 (`aarch64`) is packaged and not yet tested on hardware.
- Ships as a new release beside 1.3.0.

## 1.3.0 — 3 Dec 2026

- Added read-only UI focus state (`focus` cap): `FOCUS` returns the MPC's current screen/mode ID, the number of open modal windows (popups, file dialogs, naming keyboards), the current track column, its name, and its plugin name. Built for TrackBoy's native USB keyboard support, so a plugin can act on keys only while its own editor is on screen and no popup is open.
- Added global transport play/stop (`transport` cap): `PLAY_TOGGLE` starts the sequencer when stopped and stops it when playing, through the MPC's own `Sequencer::play` / `Sequencer::stop` + `Playback::stop`. TrackBoy's USB keyboard support maps the spacebar to it.
- Zero new hooks. Both commands run on the UI thread through the existing dispatch path, so the 3-hook safety envelope is unchanged.
- `HELLO` now advertises `,focus,transport` in `caps=` on `gen1-3.10.1.12` and `gen2-3.10.1.12`.
- `mpc-clip-ctl` now supports `focus` and `play-toggle`.
- Gen 1 (`armv7`) is verified live on an MPC One running firmware 3.10.1.12 (TrackBoy's USB keyboard focus gate and spacebar play/stop). Gen 2 (`aarch64`) focus and transport offsets come from static analysis only and are not yet tested on hardware.
- Ships as a new release beside 1.2.0.

## 1.2.0 — 3 Dec 2026

- Added read-only track & scene metadata (`meta` cap): `TRACKS` now includes trailing `color=<rrggbb>`, and `SCENES` returns `SCENE row=<r> name="..." color=<rrggbb>` for each scene row.
- Added native clip launch and stop (`launch` cap): `LAUNCH <row> [col]`, `STOP <col>`, and `STOP_ALL` (all accepting optional `if_epoch=<u32>`), routed through `MpcClipLanes`'s own UI-thread wrappers (`Sequencer::launchRow`, `Sequencer::launchClip`, `ClipPlayers::stopTrack`, `ClipPlayers::stopAll`) so MPC's native launch quantisation and Sequencer-queue posting stay intact. Zero new hooks.
- `STOP` / `STOP_ALL` return tracks to their `row=0` (Arrange / Main) clips and leave global transport running. This is native MPC Clip Matrix behaviour, not a bridge quirk.
- `HELLO` now advertises `,pos,meta,launch` in `caps=` on `gen1-3.10.1.12` and `gen2-3.10.1.12`.
- `mpc-clip-ctl` now supports `scenes`, `launch <row> [col]`, `stop <col>`, and `stop-all`.
- Gen 1 (`armv7`) is verified live on an MPC One running firmware 3.10.1.12. Gen 2 (`aarch64`) is packaged and not yet tested on hardware.
- Ships as a new release beside 1.1.0.

## 1.1.0

- Added read-only `POS` and `POS <col>` commands returning live clip playhead ticks (960 PPQ), effective loop length, independent Main `loop_len`, global `playing`/`rec`, live `bpm`, time signature (`ts_num`/`ts_den`), `seq_tick`/`seq_len`, monotonic timestamp (`ts_us`), and `epoch`.
- `HELLO` now advertises `pos` in `caps=` on profiles with verified playhead coordinates (`gen1-3.10.1.12` and `gen2-3.10.1.12`). Zero new hooks.
- `mpc-clip-ctl` now supports `pos` and `pos <col>`.
- Gen 1 (`armv7`) is verified live on an MPC One. Gen 2 (`aarch64`) is packaged and not yet tested on hardware.
- Ships as a new release beside 1.0.1.

## 1.0.1

- `LIST` now reports `loop_len` on Main (`row=0`): the track's independent loop length in ticks, or `0` when the track follows the sequence.
- Release zips for both architectures include `LICENSE` and the catalogue installer metadata. Install from the `MPC-Clip-Bridge-1.0.1` folder.
- Gen 1 is verified on an MPC One running this 1.0.1 armv7 build. The Gen 2 aarch64 zip is packaged and not tested on hardware. The original Force is still not supported.
- This is a new release beside 1.0.0.

## Writing notes from JSON

`mpc-clip-ctl write-notes` replaces the notes in one or more clips from a JSON file. The MPC's clock is 960 ticks per beat, so a sixteenth note is 240 ticks (the default step).

```json
{
  "ticks_per_step": 240,
  "clip_len_ticks": 3840,
  "tracks": [
    { "track": 1, "row": 0, "notes": [
        { "step": 0, "note": 36, "velocity": 110, "length_steps": 1 },
        { "step": 4, "note": 38, "velocity": 100, "length_steps": 1 },
        { "step": 8, "note": 36, "velocity": 110, "length_steps": 1 },
        { "step": 12, "note": 38, "velocity": 100, "length_steps": 1 }
    ] },
    { "track": 2, "row": 0, "notes": [
        { "step": 0, "note": 48, "velocity": 96, "length_steps": 4 },
        { "step": 8, "note": 55, "velocity": 96, "length_steps": 4 }
    ] }
  ]
}
```

```sh
mpc-clip-ctl write-notes pattern.json          # every track in the file
mpc-clip-ctl write-notes 2 pattern.json        # only track 2 from the file
```

- `track` is the track number as the MPC shows it, starting at 1 (track 1 is wire `col` 0). `row` is optional and defaults to 0, the Main clip; `row=<n>` on the command line overrides it.
- `step` is the start in steps, and `length_steps` is the length in whole steps (at least 1). `note` is 0-127 and `velocity` is 1-127 (the default is 100). A step is `ticks_per_step` ticks long (default 240). `length_steps` is a whole number, so use a smaller `ticks_per_step`, for example 80 (a twelfth of a beat) for triplets or 60 for shorter gates, when sixteenths are too coarse.
- `clip_len_ticks` is each clip's loop length (120 to 983040). If you leave it out, it is the end of the last note.
- Limits: at most **2048 notes per track** and **8 tracks** per file. Notes may not run past `clip_len_ticks`.
- Each written clip's loop length is set, and its old notes in that range are replaced. The **master sequence length and tempo are left alone**, so set them on the MPC to match.
- The tool checks the project epoch first and refuses to write if the project changed underneath it. `if_epoch=<u32>` pins a specific epoch, and `if_epoch=0` turns the check off.
- The target clip has to exist already. If a track has no clip at that row, the tool stops with a message asking you to create one first.

## Protocol

The socket speaks a newline-delimited line protocol on `/run/mpc-ext.sock`. `HELLO` currently advertises **protocol v2** (`proto=2`) with `caps=native_clips_rw,tracks,epoch,set_len,pos,meta,launch,focus,transport` on all four `3.10.1.12` and `3.11.0.12` profiles. The full command and response set is documented in [docs/PROTOCOL.md](docs/PROTOCOL.md).

- `TRACKS` reports each track's `col`, `type`, `name`, `plugin`, and (with `meta`) `color=<rrggbb>`. `SCENES` reports each scene row's `row`, `name`, and `color=<rrggbb>`.
- `LIST` reports the effective playback length in `len` (ticks). Main/Sequence rows (`row=0`) also report `loop_len`, the track's independent loop length in ticks. `loop_len=0` means the track follows the sequence length.
- `LAUNCH <row> [col]`, `STOP <col>`, and `STOP_ALL` (with `launch`) trigger native quantised scene/clip launches and stops via `MpcClipLanes`, rejecting out-of-range or empty slots cleanly.
- `FOCUS` (with `focus`) reports the current screen/mode ID, open modal count, and current track/plugin. `PLAY_TOGGLE` (with `transport`) toggles global play/stop.

The MPC Live III report observed `LIST` state `2` for stopped clips and `4` for playing clips. The meanings of other values are unknown.

**Important for VST2 plugins:** never perform synchronous socket I/O on the MPC's UI or audio callbacks (that would deadlock the UI thread). Run socket I/O on a background thread.

The server accepts up to 8 concurrent clients, so TrackBoy and `mpc-clip-ctl` can run at the same time.

## Build & test

Host unit tests and Docker cross-builds (outputs go to `build/`, which is gitignored):

```sh
# 1. Host unit tests (protocol parser/formatter + profile lookup & prologue checks)
cc -std=gnu11 -O2 -Wall -Wextra -Werror -o /tmp/test_proto test/test_proto.c src/proto.c && /tmp/test_proto
cc -std=gnu11 -O2 -Wall -Wextra -Werror -o /tmp/test_profiles test/test_profiles.c src/profiles.c && /tmp/test_profiles

# 2. Cross-compile Gen 1 armhf (glibc <= 2.31, 0 exported symbols) via Docker -> build/
./build_armhf.sh

# 3. Cross-compile Gen 2 aarch64 (glibc <= 2.39, 0 exported symbols) via Docker -> build/aarch64/
./build_aarch64.sh
```

### Package local builds

After both cross-builds, use the packager from an Open MPC checkout to create the two catalogue zips in `dist/`. Each zip includes `LICENSE` and an `mpc-plugin.json` with the architecture read from the built library. [Open MPC addin packaging](https://github.com/open-mpc/mpc-vst-plugins/blob/main/docs/ADDINS.md)

```sh
version=1.5.0
OPEN_MPC=/path/to/mpc-vst-plugins ./packaging/package_release.sh "$version"
python3 test/test_packaging.py "dist/MPC-Clip-Bridge-$version-mpc-armv7.zip" \
    "dist/MPC-Clip-Bridge-$version-mpc-aarch64.zip"
```

Use a new version for a new release.

## How it works

- Verifies the process, Build ID, and hook prologues as described in [Safety](#safety), then installs 3 hooks: `MpcClipLanes` constructor/destructor (to capture the live root: primary `flag=0` clip lanes and live `Project`) and `PerThreadQueues::dispatch` (UI thread only, verified via `CommandFactory -> ThreadQueues` UI sub-queue at reentrancy depth 0) to run queued socket requests on the MPC's UI thread.
- Reads notes via `MpcClipLanes::Lookup` plus `lower_bound` and libstdc++ `_Rb_tree_increment`.
- Writes, replaces, deletes, and resizes through MPC's own native `CommandFactory` (`ModifySequenceEventListCommand`, `SetClipLengthCommand`, `SetAndEnableIndependentTrackLengthCommand`), so Undo/Redo, Grid View redraw, and `.xpj` saving are preserved on any track or clip — selected or not, Drum, Plugin, Keygroup, MIDI, or CV.

MPC Undo can group consecutive bridge writes into a single step. In the Live III report, one Undo reverted three consecutive note writes.

## Credits

- MPC Clip Bridge and `mpc-clip-ctl` by Stampman3000.
- ARM32 trampoline gate and native MPC `ModifySequenceEventListCommand` / `MpcClipLanes` ABI adapted from [zsoltf/mpc-3-ce](https://github.com/zsoltf/mpc-3-ce) (MIT).
- Addin packaging and `LD_PRELOAD` coexistence conventions from [open-mpc/mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins) (`docs/ADDINS.md`).

## Licence

mpc-clip-bridge is released under the MIT License. See [LICENSE](LICENSE).

If Clip Bridge helps you work with MPC clips, you can [buy me a coffee](https://paypal.me/johnnybarter1).

## More from Stampman3000

- **Instruments** — [Twenty](https://github.com/stampman3000-jpg/twenty) ([catalogue](https://open-mpc.github.io/p/twenty.html)), [Phase](https://github.com/stampman3000-jpg/phase) ([catalogue](https://open-mpc.github.io/p/phase.html)), [OP3000](https://github.com/stampman3000-jpg/op3000) ([catalogue](https://open-mpc.github.io/p/op3000.html)), [Sidboy](https://github.com/stampman3000-jpg/sidboy) ([catalogue](https://open-mpc.github.io/p/sidboy.html)), [Resonator](https://github.com/stampman3000-jpg/mpc-resonator) ([catalogue](https://open-mpc.github.io/p/resonator.html))
- **Effects and recording** — [Twenty FX](https://github.com/stampman3000-jpg/twenty) ([catalogue](https://open-mpc.github.io/p/twenty-fx.html)), [Voxman](https://github.com/stampman3000-jpg/voxman) ([catalogue](https://open-mpc.github.io/p/voxman.html)), [Voxboy](https://github.com/stampman3000-jpg/voxman) ([catalogue](https://open-mpc.github.io/p/voxboy.html)), [Tributary](https://github.com/stampman3000-jpg/mpc-tributary) ([catalogue](https://open-mpc.github.io/p/tributary.html)), [Stream](https://github.com/stampman3000-jpg/mpc-stream) ([catalogue](https://open-mpc.github.io/p/stream.html)), [Recorder](https://github.com/stampman3000-jpg/mpc-recorder) ([catalogue](https://open-mpc.github.io/p/recorder.html))
- **Sequencing and clips** — [TrackBoy](https://github.com/stampman3000-jpg/trackboy) ([catalogue](https://open-mpc.github.io/p/trackboy.html)), [Groover](https://github.com/stampman3000-jpg/groover) ([catalogue](https://open-mpc.github.io/p/groover.html))
