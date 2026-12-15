# Protocol for `/run/mpc-ext.sock`

Clip Bridge 1.5.0 speaks **protocol 2**. The public C/C++ header uses the existing `HELLO` handshake, so a plugin can check the wire version, the capabilities and project readiness before editing. The addin release number and the SDK version each have their own lifecycle. [Getting started](GETTING_STARTED.md) · [Versioning](../README.md#compatibility-and-versions)

## Transport and framing

- Connect to the local Unix domain **stream** socket at **`/run/mpc-ext.sock`**. The server sets permissions to `0660`. The CLI accepts the `MPC_EXT_SOCK` environment override. The SDK takes an explicit path for host tests.
- Each request starts with an uppercase command and ends its header with LF (`\n`). The two batch commands then take exactly the declared number of note lines. CR bytes are ignored in requests. Empty lines are ignored between requests, and an empty line within a batch counts as a malformed note line. Header and body lines retain at most **511 bytes** before the LF. The server silently drops excess bytes.
- A reply is either one LF-terminated `OK` or `ERR` line, or a series of records followed by `END count=<k>`. The count is the number of records, excluding the `TRANSPORT` header in a batched `POS` reply. `END count=0` is a valid empty result. The connection can carry many request/reply pairs. Read through the appropriate terminator before sending the next command. Stream reads can contain a fragment of a line or several lines.
- A malformed note line rejects the batch as a whole after consuming the remaining declared body lines. A rejected header generates its error immediately. A disconnected client discards any incomplete batch. Reconnect after a timeout, truncated reply or framing error.
- The server accepts **8 clients** and closes additional sockets after accepting them. One server worker dispatches requests serially, including requests from different clients. Without a captured project root, a valid `HELLO` returns `ready=0`, and other valid commands return `ERR mpc_not_ready`.

## Threading and retries

Run all socket work on a background thread. Socket requests use the MPC UI thread to read or change the project. A synchronous call from a VST UI callback can deadlock that thread, and any socket call in an audio callback can block playback. Queue work from callbacks and publish results through a non-blocking snapshot or atomic status.

The server tries to cancel a request still waiting for the UI thread after approximately **2 seconds**, returning `ERR ui_thread_timeout`. It waits for completion once the UI thread has claimed the request. A client-side timeout or disconnect can therefore leave the outcome of an edit unknown. Read back the destination before retrying a mutation. Each command runs independently under its own epoch guard. A series of writes may finish only partway.

## Timing and addressing

- Timing is MPC's native **960 PPQ**. `240` ticks is one 16th-note step; `3840` ticks is one 4/4 bar.
- `col` and `row` are 0-based. The parser rejects values `>= 128`. The live grid may be smaller; a command whose `col`/`row` is outside the current grid returns `ERR clip_out_of_range`.
- `row=0` is the current **Main / Sequence** clip. `row>=1` is a **Clip Matrix** slot.
- Append `if_epoch=<u32>` where the command syntax permits it. Use unsigned decimal and take the value from a ready `HELLO` on the current connection. `0` (or omitted) means no check. If it is non-zero and does not equal the live project epoch, the command fails with `ERR epoch_mismatch`.

## Note lines

Used as the body of `WRITE_BATCH` and `REPLACE`, and as the fields of one-line `WRITE`:

```
<note> <tick> <vel> <len> [prob]
```

| Field | Range | Notes |
|---|---|---|
| `note` | 0..127 | MIDI note number |
| `tick` | `>= 0` | Start time in ticks from the clip start, signed 64-bit on the wire |
| `vel` | 1..127 | Velocity |
| `len` | `>= 1` | Duration in ticks, signed 64-bit on the wire |
| `prob` | 0..100 | Percent, defaults to **100** |

`WRITE_BATCH` and `REPLACE` validate the note fields independently of the track loop length. Keep note placement and lengths within the loop if you want them to play there.

## Commands

Angle brackets stand for values and square brackets enclose optional fields. Reply fields use `key=value`. Quoted names may contain spaces. Accept extra reply fields you do not need and check capabilities before using optional commands.

### `HELLO`

```
HELLO
```

Success:

```
OK proto=2 fw=<fw> caps=native_clips_rw,tracks,epoch,set_len[,pos][,meta][,launch][,focus][,transport] epoch=<u32> rev=<u32> ready=<0|1> cols=<N> rows=<M> sel_col=<c> sel_row=<r> seq_mode=<0|1>
```

- `fw` is the profile's firmware string (for the shipped profiles, `3.10.1.12`), or `unknown` if no profile is bound.
- `caps` is `native_clips_rw,tracks,epoch,set_len,pos,meta,launch,focus,transport` on the shipped 3.10.1.12 and 3.11.0.12 profiles. The final five capabilities are profile-dependent. An advertised capability marks a configured command family. See the hardware test record below for the scope of verification.
- `ready` is `1` only when the live clip-lanes context could be resolved on the UI thread. If the addin is loaded but no project root is available yet, `HELLO` still succeeds with `ready=0`, `sel_col=-1`, `sel_row=-1`, and `epoch`/`rev`/`cols`/`rows` at `0`.
- `epoch` increments when the live `Project` pointer changes (and wraps from `0` to `1`, never staying at `0` after a bump). Use it with `if_epoch=` to avoid writing into a newly loaded project. It is scoped to the bridge process and does not guard against track reordering, selection changes or concurrent edits in the same project.
- `rev` is a cheap change counter. On `HELLO` when `ready=1`, it is updated from an O(clips) fingerprint of RB-tree header words, clip lengths, selected slot, and track identity (the first 16 columns and 9 rows only). Clients can use `(epoch, rev)` as a polling hint. Refresh the target before applying a stale edit, since this fingerprint can miss changes.
- `sel_col` / `sel_row` are the selected slot, or `-1` if unknown. `seq_mode` is `1` when the project's selected-is-sequence flag is set, else `0`. In sequence mode, `sel_row` is reported as `0`.

### `TRACKS`

```
TRACKS
```

Success: zero or more `TRACK` lines, then `END`:

```
TRACK col=<c> type=<drum|plugin|keygroup|midi|cv|audio|other> name="<track>" plugin="<vst>" [color=<rrggbb>]
...
END count=<k>
```

- Types come from the track program's vtable: `drum`, `plugin`, `keygroup`, `midi`, `cv`, `audio`, or `other`.
- `plugin="..."` is filled only for `type=plugin`. Otherwise it is empty.
- `color=<rrggbb>` is present when the active profile advertises `meta` (`000000` if unset; lower 24 RGB bits of MPC's JUCE colour).
- Names come from JUCE strings. Bytes below 0x20, `DEL`, and `"` are replaced with a space. Name and plugin fields are capped at 63 bytes. At most **128** tracks are returned. Byte truncation can split a UTF-8 character.

### `SCENES`

```
SCENES
```

Success: zero or more `SCENE` lines, then `END`:

```
SCENE row=<r> name="<scene>" color=<rrggbb>
...
END count=<k>
```

- Returns up to `min(rows, scene_count, 128)` scenes starting at `row=0`.
- `name="..."` is sanitised identically to `TRACKS` (capped at 63 bytes).
- `color=<rrggbb>` is the scene's 24-bit RGB colour in lowercase hex (`000000` if the scene has no colour set).
- Returns `ERR meta_unavailable` if the active profile does not advertise `meta`.

### `LIST`

```
LIST
```

Success:

```
CLIP col=<c> row=0 state=<s> notes=<n> len=<ticks> sel=<0|1> loop_len=<ticks>
CLIP col=<c> row=<r> state=<s> notes=<n> len=<ticks> sel=<0|1>
...
END count=<k>
```

- Only slots that currently hold a clip with a valid event owner are listed (empty Clip Matrix slots are omitted). At most **512** clips.
- `notes` is the count of note events (event type byte `3`) in that clip, examined up to 8192 tree nodes.
- `len` is the effective playback length in ticks. On `row=0` it is the sequence length or, when enabled, the track's independent loop length. On `row>0` it is the clip extent.
- `loop_len` appears on `row=0` and gives the track's independent loop length in ticks. `loop_len=0` means the track follows the sequence length.
- `sel` is `1` when this slot is the selected column and row from `HELLO`.
- `state` is the raw `uint32` returned by MPC's clip-state function. A community test on MPC Live III observed `2` for stopped clips and `4` for playing clips. The meanings of other values are unknown.

### `POS [col]`

Returns live playback position and global transport state without walking any event RB-trees.

Single-track form:

```
POS <col>
```

Success (single line):

```
OK col=<c> row=<r> state=<s> tick=<t> len=<ticks> [loop_len=<ticks>] playing=<0|1> seq_tick=<t> seq_len=<ticks> bpm=<f.2f> ts_us=<u64> epoch=<u32>
```

Batched form (active or queued tracks and global transport in one UI-thread sample):

```
POS
```

Success (multi-line):

```
TRANSPORT playing=<0|1> rec=<0|1> bpm=<f.2f> ts_num=<n> ts_den=<d> seq_tick=<t> seq_len=<ticks> ts_us=<u64> epoch=<u32>
CLIP col=<c> row=<r> state=<s> tick=<t> len=<ticks> [loop_len=<ticks>]
...
END count=<k>
```

- `row` is the active row (`0` = Main/Sequence, `>= 1` = Clip Matrix), or `-1` in `POS <col>` when no clip is active on that track (`tick=-1`, `len=0`).
- `tick` is the clip-relative playhead position in native 960 PPQ ticks.
- `loop_len` is present on `row=0` (`0` = follows sequence length, `> 0` = independent track loop) and omitted on `row != 0`.
- `seq_tick` and `seq_len` are sequence position and length at 960 PPQ. `bpm` gives the effective tempo in beats per minute to two decimal places, or `0.00` when unavailable. The batched header also includes the record flag `rec` and time signature `ts_num/ts_den`.
- `ts_us` is `CLOCK_MONOTONIC` in microseconds captured at sample time for client-side interpolation.
- Returns `ERR pos_unavailable` if the active profile does not support playhead queries.

### `READ <col> <row>`

```
READ <col> <row>
```

Success:

```
NOTE tick=<t> note=<0..127> vel=<1..127> len=<ticks> prob=<0..100>
...
END count=<k>
```

- Returns note events only (type byte `3`), in tree order, starting from tick 0, up to **2048** notes (further notes are skipped). The walk stops after 8192 events. `END count=` reports what was sent. There is no pagination or truncation flag. Compare with `LIST notes=` before replacing the whole clip if you need to preserve all notes.
- Velocity is converted from MPC's 0..1 float and clamped to 1..127. Pitch, duration and probability come from the native note event. The SDK reports a malformed reply if a native field falls outside the documented note ranges.
- If the slot has no clip: `ERR no_clip_at_slot`. `READ` does not auto-create clips.

### `WRITE <col> <row> <note> <tick> <vel> <len> [prob] [if_epoch=<u32>]`

One-line shorthand for a single-note `WRITE_BATCH`. It uses the same note bounds and can create an empty Matrix slot under the same conditions. Default `prob` is 100.

Success: `OK written=<N>` with `N` at most 1.

This is **additive**. It does not clear existing notes in the slot.

### `WRITE_BATCH <col> <row> <N> [if_epoch=<u32>]`

```
WRITE_BATCH <col> <row> <N> [if_epoch=<u32>]
<note> <tick> <vel> <len> [prob]
...  (exactly N lines)
```

- `N` must be in **1..512**.
- After all `N` note lines are read, they are inserted as one native MPC command (one Undo step) via `ModifySequenceEventListCommand`.
- Success: `OK written=<N'>` where `N'` counts the notes in the native add set. Duplicate events can collapse in that set. Use `READ` if your edit needs to verify the resulting clip.
- Also additive: existing notes are left in place.
- For `row>=1`, if the Clip Matrix slot is empty, an empty clip is created first (`CLIP_CREATE`) and then the notes are written. `row=0` is not auto-created; a missing Main clip returns `ERR no_clip_at_slot`.

### `REPLACE <col> <row> <del_note|-1> <t0> <t1> <add_N> [if_epoch=<u32>]`

```
REPLACE <col> <row> <del_note|-1> <t0> <t1> <add_N> [if_epoch=<u32>]
<note> <tick> <vel> <len> [prob]
...  (exactly add_N lines; add_N may be 0)
```

- `del_note` is `-1` (any note) or `0..127`.
- The parser requires `t0 >= 0` and `t1 >= t0`. `add_N` is `0..512`.
- Notes whose tick is in the half-open range `[t0, t1)` and whose pitch matches `del_note` (or any pitch if `-1`) are removed. If `t1 == t0`, the runtime delete pass is skipped (`tick_end > tick_start` is required to walk the tree).
- The `add_N` notes are then inserted. Removal and insertion are submitted together as one native command (one Undo step).
- Success: `OK removed=<R> added=<A>`. These are the sizes of the two native event sets. Inserted notes can fall outside the delete range.
- Auto-creates an empty `row>=1` slot when `add_N > 0` and the slot has no clip. If `add_N` is 0 and there is no clip, the result is `ERR no_clip_at_slot`.

### `DELETE <col> <row> <note|-1> <tick_start> <tick_end> [if_epoch=<u32>]`

```
DELETE <col> <row> <note|-1> <tick_start> <tick_end> [if_epoch=<u32>]
```

- `note` is `-1` (any) or `0..127`. The parser requires `tick_start >= 0` and `tick_end > tick_start` (equal ticks are rejected).
- Deletes matching note events with tick in the half-open range `[tick_start, tick_end)`.
- Success: `OK deleted=<N>`.

### `CLEAR <col> <row> [if_epoch=<u32>]`

```
CLEAR <col> <row> [if_epoch=<u32>]
```

Deletes note events whose starts are in `[0, INT64_MAX)`. Like `READ`, `REPLACE` and `DELETE`, it examines at most 8192 event nodes. Other event types are preserved.

Success: `OK deleted=<N>`.

### `SET_LEN <col> <row> <len_ticks> [if_epoch=<u32>]`

```
SET_LEN <col> <row> <len_ticks> [if_epoch=<u32>]
```

- `len_ticks` must be in **120 .. 983040** inclusive (`983040` is `960 * 4 * 256`). Values below 120 are rejected by the parser (the unit tests cover this).
- `row=0` sets the track's independent Main/Sequence loop length (`SetAndEnableIndependentTrackLengthCommand`). The reported `len` is the length actually in effect afterwards (independent loop length if enabled, otherwise the sequence length).
- `row>=1` sets the Clip Matrix clip length (`SetClipLengthCommand`). If the slot is empty, an empty clip is created first.
- Success: `OK len=<ticks>`.

### `LAUNCH <row> [col] [if_epoch=<u32>]`

Triggers a native MPC clip or scene launch through `MpcClipLanes`'s UI-thread wrapper (preserving native launch quantisation and Sequencer-queue posting). Non-undoable transport action.

Row / scene launch:

```
LAUNCH <row> [if_epoch=<u32>]
```

Success: `OK row=<r>`.

Single-clip launch:

```
LAUNCH <row> <col> [if_epoch=<u32>]
```

Success: `OK row=<r> col=<c>`.

- Validates `row < rows` (and `col < cols` when `col` is given); out-of-range indexes return `ERR clip_out_of_range`.
- For single-clip launch, validates the track (`ERR invalid_track`) and that the slot holds a clip (`ERR no_clip_at_slot`).
- For row launch, validates that at least one column in `row` holds a clip (`ERR no_clip_at_slot`).
- Returns `ERR launch_unavailable` if the active profile does not advertise `launch`.

### `STOP <col> [if_epoch=<u32>]`

Stops the active Clip Matrix clip on track `col` via `MpcClipLanes`'s UI-thread wrapper (`ClipPlayers::stopTrack` with `row=0`).

```
STOP <col> [if_epoch=<u32>]
```

Success: `OK col=<c>`.

- Validates `col < cols` (`ERR clip_out_of_range`) and track validity (`ERR invalid_track`).
- Matches MPC's native Clip Matrix behaviour: stopping a Clip Matrix clip (`row >= 1`) returns that track to its `row=0` (Arrange / Main sequence) clip rather than muting the track or stopping global transport.

### `STOP_ALL [if_epoch=<u32>]`

Stops all playing Clip Matrix clips via `MpcClipLanes`'s UI-thread wrapper (`ClipPlayers::stopAll`).

```
STOP_ALL [if_epoch=<u32>]
```

Success: `OK`.

- Matches MPC's native Clip Matrix Stop All behaviour: returns all columns to their `row=0` (Arrange / Main sequence) clips and leaves global transport state alone.

### `FOCUS`

Read-only snapshot of what the MPC UI is showing, taken on the UI thread. Added in 1.3.0 (cap `focus`).

```
FOCUS
```

Success:

```
OK mode=0x<hex> modal=<N> col=<c> track="<name>" plugin="<name>" epoch=<u32>
```

- `mode` is the MPC's current screen/mode ID from its `EngineMode` manager (for example `0x2081` while a plugin's edit screen is open on Gen 1 3.10.1.12). Treat it as an opaque ID: compare it with a value your plugin observed while its own UI was visible. `0` if the mode manager could not be validated.
- `modal` is the number of open modal components (popups, alert windows, file dialogs, naming keyboards). `0` means nothing modal is open.
- `col` is the current track's column, or `-1` if it could not be matched. `track` is that track's name. `plugin` is its plugin program name for plugin tracks, otherwise empty.
- `epoch` is the live project epoch, as in `HELLO`.
- Intended use: a plugin reading a USB keyboard only acts on keys while `mode` matches its own edit screen, `modal=0`, and `plugin` is itself, so typing in MPC naming screens and dialogs never reaches the plugin.
- Returns `ERR focus_unavailable` if the active profile does not advertise `focus`.
- Gen 1 (`gen1-3.10.1.12`) is hardware-verified on an MPC One. Gen 1 on `3.11.0.12` is hardware-verified on an MPC One too. Gen 2 (`gen2-3.10.1.12`, `gen2-3.11.0.12`) offsets come from static analysis and are untested on hardware (`3.11.0.12` is experimental).

### `PLAY_TOGGLE`

Toggles global transport. Added in 1.3.0 (cap `transport`). Non-undoable transport action.

```
PLAY_TOGGLE
```

Success: `OK playing=<0|1>` (the state requested by this call).

- If the sequencer is playing, calls the MPC's own `Sequencer::stop` then `Playback::stop`. Otherwise it calls `Sequencer::play`.
- Returns `ERR invalid_sequencer` / `ERR invalid_playback` if the sequencer or playback object cannot be validated, and `ERR transport_unavailable` if the active profile does not advertise `transport`.
- Gen 1 is hardware-verified on an MPC One. Gen 2 is static analysis only and untested on hardware.

## Errors

Every failure is a single line:

```
ERR <message>
```

Parser / framing messages (from `src/proto.c`, or a bad note line in a batch):

- `empty command`
- `unknown command`
- `bad note line (want: note tick vel len [prob])`
- `note field out of range`
- `usage: READ <col> <row>`
- `usage: WRITE <col> <row> <note> <tick> <vel> <len> [prob]`
- `usage: WRITE_BATCH <col> <row> <1..512> [if_epoch=<u32>]`
- `usage: REPLACE <col> <row> <del_note|-1> <t0> <t1> <add_count> [if_epoch=<u32>]`
- `usage: DELETE <col> <row> <note|-1> <tick_start> <tick_end> [if_epoch=<u32>]`
- `usage: CLEAR <col> <row> [if_epoch=<u32>]`
- `usage: SET_LEN <col> <row> <len_ticks> [if_epoch=<u32>]`
- `usage: POS [col]`
- `usage: SCENES`
- `usage: LAUNCH <row> [col] [if_epoch=<u32>]`
- `usage: STOP <col> [if_epoch=<u32>]`
- `usage: STOP_ALL [if_epoch=<u32>]`
- `usage: FOCUS`
- `usage: PLAY_TOGGLE`

Runtime messages (from `src/bridge.c`):

- `mpc_not_ready` — no live project/lanes context (or `HELLO` would report `ready=0`)
- `missing_rb_increment` — `dlsym` of `_ZSt18_Rb_tree_incrementPKSt18_Rb_tree_node_base` failed
- `epoch_mismatch` — `if_epoch=` did not match the live epoch
- `clip_out_of_range` — `col`/`row` outside the current grid
- `invalid_track` — target column has no valid track
- `invalid_sequence` — `SET_LEN` on a Clip Matrix row could not resolve the current sequence
- `no_clip_at_slot` — no clip at that slot or row (and auto-create did not apply or failed)
- `invalid_event_owner` — clip exists but its event-list owner is not valid
- `pos_unavailable` — active profile does not support `POS`
- `meta_unavailable` — active profile does not support `SCENES` / metadata
- `launch_unavailable` — active profile does not support `LAUNCH` / `STOP` / `STOP_ALL`
- `focus_unavailable` — active profile does not support `FOCUS`
- `transport_unavailable` — active profile does not support `PLAY_TOGGLE`
- `invalid_sequencer` / `invalid_playback` — `PLAY_TOGGLE` could not validate the sequencer or playback object
- `unsupported_cmd` — reached the UI handler with an unexpected command kind
- `ui_thread_timeout` — the server cancelled a request before the UI thread claimed it
- `failed` / `unknown` — generic formatter fallbacks for an unspecified error or reply kind

## Limits

| Limit | Value |
|---|---|
| Protocol version | 2 |
| Max batch / replace notes | 512 |
| Max notes in a `READ` response | 2048 |
| Max clips in a `LIST` response | 512 |
| Max tracks in a `TRACKS` response | 128 |
| Max scenes in a `SCENES` response | 128 |
| Max clients | 8 |
| Input line length | 511 bytes before LF |
| Reply buffer | 128 KiB shared by the server, including the internal NUL terminator |
| Event nodes examined in a note scan | 8192 |

The formatter can cut off a very large reply at the buffer limit without sending an error. A valid multiline reply always has `END` with a matching record count. The note counts and `rev` hint are bounded views of the project.

## Hardware coverage

- **Gen 1 MPC One, MPC OS 3.10.1.12.** The public test record includes native note read/write (1.0.0 and 1.0.1), Main independent loop lengths (1.0.1), focus and play/stop (1.3.0), and 1.4.0 CLI writes with readback of two 24-bar pieces. [Tested builds](../tested.json)
- **Gen 1 MPC One, MPC OS 3.11.0.12 (1.5.0).** Verified on 15 Dec 2026: HELLO with the full capability list, tracks, scenes, focus, play and stop, playhead position, clip launch, stop and stop-all, plus TrackBoy. Gen 2 on 3.11.0.12 is experimental and has no hardware entry.
- **Gen 2 MPC Live III, MPC OS 3.10.1.12.** A community test on an earlier source build reported working `HELLO`, `TRACKS`, `LIST`, `READ`, `WRITE` and `DELETE` on plugin tracks. The 1.4.0 Gen 2 package and later command families have no Gen 2 hardware entry in `tested.json`. [Community test scope](../README.md#supported-builds)

The profiles list other models for the same firmware builds. The original Akai Force is outside the supported profiles. [Supported builds](../README.md#supported-builds)

## `mpc-clip-ctl`

The CLI talks to `/run/mpc-ext.sock` (or `MPC_EXT_SOCK`) and supports: `hello`, `tracks`, `scenes`, `list`, `pos [col]`, `launch <row> [col]`, `stop <col>`, `stop-all`, `focus`, `play-toggle`, `read`, `write`, `write-notes`, `delete`, `clear`, `set-len`, and `demo-2track` (writes a 22-note drum pattern to column 0 and an 8-note bass line to column 1, then reads both back). `demo-2track` still sends `WRITE_BATCH` directly.

`write-notes <track> <json> [row=<u>] [if_epoch=<u32>]` (or `write-notes <json> ...` for every track in the file) is the CLI's JSON import. `<track>` is 1-based (MPC UI track 1 = wire `col` 0). The JSON may be a single track object or a document with a `tracks` array; each note is `{step, note, velocity, length_steps}` in sixteenth-note steps. The CLI `HELLO`s first, uses the live `epoch` as `if_epoch` unless `if_epoch=` is given (`if_epoch=0` disables the guard), `SET_LEN`s the clip to `clip_len_ticks` (default 240 ticks per step), then sends `REPLACE <col> <row> -1 0 <len> <N>` — the same wire command TrackBoy uses for region edits. Batches over 512 notes are split: the first chunk deletes `[0, len)`, later chunks append with an empty delete window `[0, 0)`. It does not set the master sequence length; `SET_LEN` on `row=0` only enables that track's independent loop.
