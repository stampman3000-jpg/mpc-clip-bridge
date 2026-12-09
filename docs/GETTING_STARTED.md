# Write your first clip

With a working Open MPC toolchain and Clip Bridge installed, Hello Clip takes about ten minutes from build to checking your first four notes. The example is a VST2 insert with a **Write Clip** button and a status readout.

## 1. Set up the addin and the build

Install Clip Bridge **1.4.0 or later** for your MPC generation on a supported firmware build. This is the addin version used in the quickstart. The client checks wire protocol 2 at runtime. [Clip Bridge installation](../README.md#install)

You need Docker with ARMv7 and AArch64 support, Python 3.8 or later, and an Open MPC VST SDK checkout. Build and stage the example from the Clip Bridge repository root. [Open MPC VST SDK](https://github.com/open-mpc/mpc-vst-plugins)

```sh
OPEN_MPC=/path/to/mpc-vst-plugins
"$OPEN_MPC/tools/build_port.sh" examples/hello-clip/vst.json all
python3 examples/hello-clip/stage.py
```

The build uses the same VST2 wrapper and Docker toolchain as the Open MPC plugins. Gen 1 uses GCC 11 on Bullseye with ARM hard float. Gen 2 uses GCC 12 on Bookworm with AArch64. To build just one, pass `armv7` or `aarch64` in place of `all`, then pass the same architecture to `stage.py`.

## 2. Write the four notes

1. With **Preferences → Enhancements → External Plugin Support** enabled, copy the staged `Stampman3000 - VST - Hello Clip` folder for your device from `examples/hello-clip/build/install/armv7/` or `examples/hello-clip/build/install/aarch64/` into `VST2 Plugins` at the root of your MPC drive.
2. Open a scratch project. On **track 1**, put a playable note program, add an empty one-bar clip in the first Clip Matrix row, and load **Hello Clip** as an insert.
3. Open the Hello Clip editor and tap **Write Clip**. When it says **Wrote 4 notes**, open that clip in Grid View. You should see C, E, G and C one octave up, starting at ticks 0, 240, 480 and 720. The button adds notes to this slot. Use Undo to take out the write.

`col=0,row=1` is fixed in the example so the target stays the same when you open the plugin editor. Change it in [engine.c](../examples/hello-clip/engine.c) when trying another slot.

## 3. Use the header in your own VST

Vendor `sdk/clipbridge.h` with its MIT licence and include it from C99 or C++. Strict C99 builds can use `-D_POSIX_C_SOURCE=200809L`. The header uses only libc and POSIX. [Header](../sdk/clipbridge.h) · [MIT licence](../LICENSE)

Queue the user's edit from your plugin callback. On your worker, initialize a `clipbridge_client`, call `clipbridge_connect(&client, NULL, 3000)` for `/run/mpc-ext.sock`, then call `clipbridge_hello`. Wait for `info.ready` and check `clipbridge_has_capability(&info, "native_clips_rw")`. The example uses a three-second budget for connect and a fresh budget for each full command and reply.

From that worker, use `clipbridge_read` for the existing notes or `clipbridge_write` to append up to 512 notes. Use `clipbridge_replace` to remove matching note starts in a half-open tick range and add notes in one command. Pass the current `info.epoch` to every edit, check the reported count, and close the connection when the job is done. A clip's track loop length can be set separately with `clipbridge_set_length`. [Example worker and VST callbacks](../examples/hello-clip/engine.c)

- A `clipbridge_read` caller supplies the note buffer. If it is too small, the SDK drains the reply, returns `CLIPBRIDGE_BUFFER_TOO_SMALL`, and reports the record count. The server itself returns at most `CLIPBRIDGE_MAX_READ_NOTES` notes.
- `CLIPBRIDGE_NOT_PRESENT` means no listener is available. Keep the plugin usable. TrackBoy switches to plain MIDI. A plugin that needs native editing can disable its write control and show **Install Clip Bridge**.
- A successful `HELLO` with `ready=0` means the addin is listening and waiting for a project. Try the handshake again on the worker. For `CLIPBRIDGE_EPOCH_MISMATCH`, refresh the project and target before the next edit.
- `clipbridge_error(&client)` gives the last diagnostic, including the original text of a bridge error. A timeout, I/O failure, malformed reply, or unsupported protocol closes the connection. If an edit loses its reply, reconnect and read back the clip before retrying. [Protocol and limits](PROTOCOL.md)

## Declare the dependency

For an Open MPC catalogue release that requires native clips, pass `--depends 'clip-bridge>=1.4.0'` to `tools/release.py`. The resulting `mpc-plugin.json` contains this field, which lets catalogue installers select the addin for the user's MPC generation.

```json
{
  "depends": ["clip-bridge>=1.4.0"]
}
```

For apps that work over MIDI without Clip Bridge, omit the mandatory `depends` entry and link the addin in your install guide. The runtime check still handles a disabled addin, an unsupported firmware build, or a manual plugin install. [Open MPC dependency specification](https://github.com/open-mpc/mpc-vst-plugins/blob/main/docs/CATALOG_SPEC.md#dependencies-2026-10-26)

## Try it without an MPC

Run `make -C tests` with a C/C++ compiler and Python 3. The tests use a temporary local Unix socket. To use the mock from a local host program, run `tests/build/mock-bridge /tmp/hello-clip-test.sock` and pass that path to `clipbridge_connect`. The example worker also accepts the path through `MPC_EXT_SOCK`.
