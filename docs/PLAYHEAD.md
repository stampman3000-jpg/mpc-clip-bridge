# Clip Playhead Design (`POS`)

This document plans the safest, lowest-risk way to expose live clip and sequence playback position over `/run/mpc-ext.sock` so external plugins (such as TrackBoy and sd88me's MPC-ForceLink) can draw an exact, jitter-free playhead.

## Why existing data is not enough

- **`LIST` only gives coarse state and is too heavy to poll:** `LIST` returns raw `state` (`2` = stopped, `4` = playing) and walks every clip's event RB-tree (`count_note_events`, up to 8192 nodes per clip). That is fine on a `rev` change, but too expensive to call at 15–20 Hz.
- **VST2 `getTimeInfo()` cannot track Clip Matrix phase:** A VST2 plugin's host callback only sees the global master transport (`ppqPos`, `bpm`, play/stop). It cannot know when a Clip Matrix clip (`row >= 1`) was launched, whether it has an independent loop length, or how a Main (`row = 0`) independent track loop (`loop_len > 0`) wraps relative to the sequence. Non-VST clients (`mpc-clip-ctl`, helper daemons) do not have `getTimeInfo()` at all.
- **`HELLO rev` does not track playback:** `rev` fingerprints clip structure and selection only, so playhead tracking needs its own lightweight query.

## What the bridge already reaches

The shipped `3.10.1.12` profiles (`src/profiles.h`, `src/profiles.c`) already resolve these live objects on MPC's UI thread via `HOOK_UI_DRAIN` (`PerThreadQueues::dispatch`, depth 0):

- `Root*` (`g_root`) -> `Project*` (`off_root_project`) and primary `MpcClipLanes*` (`off_root_lanes`, `flag == 0`)
- `MpcClipLanes` vtable slots `4` (`clip_state`), `6` (`clip_lookup`), `10` (`clip_create`), `20` (`clip_track`)
- `Project*` -> `cur_sequence` (`off_project_cur_sequence`), `sel_track`, `sel_row`, `sel_is_seq`
- `Sequence*` -> `off_sequence_length` (ticks at 960 PPQ)
- `Track*` -> `off_track_loop_mode`, `off_track_loop_len`, `off_track_loop_en`
- `Clip*` -> `rva_clip_extent` (effective playback length in ticks)

## Where MPC holds live position (three-tier strategy)

### Tier 1 (Preferred, zero new hooks): UI-safe clip progress on `MpcClipLanes`

MPC's own Clip Matrix UI draws a live progress indicator on every playing clip cell. That UI reads from `MpcClipLanes` (or a playback view-model it owns). Finding that getter (likely another vtable slot on `MpcClipLanes` or a member on `Clip`/`Project`) lets `POS` run inside the existing `execute_on_ui_thread()` handler with **zero new hooks** and the exact same 3-hook safety envelope as v1.0.1.

Things to verify in the spike:
- Whether the getter returns integer ticks (960 PPQ) or normalized progress (`float` `0.0..1.0`). A 32-bit `float` has 24 bits of precision (~16.7M steps), which is sub-tick accurate even for long clips (`tick = llround(progress * len)`), as long as its UI update cadence is >= 20–30 Hz.
- How Main (`row = 0`) behaves in both modes: following sequence (`loop_len == 0`) vs. independent track loop (`loop_len > 0`).
- Behaviour across queued launches, queued stops, loop wrap, transport jumps, and sequence/project switches.

### Tier 2 (Global transport, zero new hooks): `Root` / `Project` / `Sequence` transport fields

Global transport (`playing`, `recording`, `seq_tick`, `seq_len`, `bpm`, `ts_num`/`ts_den`) almost certainly lives on a `Transport` / `Sequencer` object owned by `Root` or `Project`, with tempo/meter on `Sequence` or `Project`. Reading it in the same UI-thread handler gives:
- Exact global playhead and `bpm` for client-side interpolation.
- Exact Main (`row = 0`) tick whenever `loop_len == 0` (even before Clip Matrix progress is wired).

### Tier 3 (Fallback only): Audio-thread seqlock snapshot

If UI-side progress turns out to be absent or too coarse (e.g. quantized to whole beats), the audio scheduler owns the sample-accurate cursor. Reading audio-owned memory directly from the UI or socket thread is unsafe (lifetime races on project switch, and 64-bit tick tearing on ARM32). Publishing from the audio thread would require a 4th hook writing a fixed-size, lock-free seqlock snapshot (zero allocation, zero mutexes, zero syscalls). **Do not add an audio-thread hook unless Tiers 1 and 2 prove insufficient.**

## Polling vs. push/subscribe and timing accuracy

### Why a batched `POS` poll beats both per-track polling and push

1. **Dispatch cadence constraint:** In `src/bridge.c`, `dispatch_to_ui()` serializes on `g_client_mu` and waits (1 ms `nanosleep` loop) for `HOOK_UI_DRAIN` (`PerThreadQueues::dispatch`) on the MPC UI thread, which runs at roughly UI frame rate (~16–33 ms during playback).
   - Polling 8 tracks with 8 separate `POS <col>` requests would take up to 8 UI dispatch cycles (>100 ms!).
   - A **single batched `POS`** command reads global transport and all active tracks in **one** UI-thread dispatch with **one** coherent timestamp.
2. **Polling vs. push:** At 120 BPM, 960 PPQ advances ~1 tick every 0.52 ms. Push/subscribe for raw ticks would still have to be throttled to 15–30 Hz on the server, adding per-client non-blocking write queues and breaking `proto=2`'s request/response framing without improving accuracy.
3. **15–20 Hz poll + client-side interpolation:** Polling batched `POS` every 50–66 ms (~300 bytes over a local Unix socket, negligible CPU) and stamping each sample with `CLOCK_MONOTONIC` microseconds (`ts_us`) at capture time lets any plugin render a smooth 60 fps playhead:

```text
est_tick = (tick + (now_us - ts_us) * bpm * 960 / 60_000_000) % len
```

Clients snap/reset the estimate on loop wrap, `state` change, `playing=0`, active `row` change, or `epoch` change.

Optional low-risk latency improvement in `dispatch_to_ui()`: replace the 1 ms `nanosleep` poll with a shorter sleep (e.g. 250 µs) or condition-variable wakeup from `HOOK_UI_DRAIN` to eliminate 0–1 ms wakeup quantization.

## Proposed protocol shape

Advertise `pos` in `HELLO caps=` only on profiles where the position coordinates are verified (profiles without it return `ERR pos_unavailable`). Positional arguments match `READ`, `DELETE`, and `SET_LEN` in [docs/PROTOCOL.md](PROTOCOL.md).

### 1. Single-track query (1-line reply, ideal for single-track sequencers)

```text
POS <col>
```

Response:

```text
OK col=0 row=0 state=4 tick=720 len=3840 loop_len=0 playing=1 seq_tick=720 seq_len=3840 bpm=120.00 ts_us=184920312 epoch=3
```

- `col`: 0-based track index (same as `TRACKS col=` and `LIST col=`).
- `row`: active/playing row (`0` = Main, `>= 1` = Clip Matrix), or `-1` if no clip is playing/queued on that track.
- `state`: raw `uint32` clip state (`2` = stopped, `4` = playing, etc.).
- `tick`: clip-relative tick (`0 .. len-1` at 960 PPQ), or `-1` when stopped/inactive.
- `len`: effective playback length in ticks (matches `LIST len=`).
- `loop_len`: present on `row=0` (`0` = follows sequence length, `> 0` = independent track loop). Omitted when `row != 0`.
- `playing`: `1` if global transport is running, `0` if stopped.
- `seq_tick` / `seq_len`: global sequence position and length in ticks.
- `bpm`: current tempo in BPM (2 decimal places).
- `ts_us`: `CLOCK_MONOTONIC` capture timestamp in microseconds.
- `epoch`: live project epoch (discard samples if `epoch` changed).

### 2. Batched query (all active tracks + transport in one UI-thread sample)

```text
POS
```

Response:

```text
TRANSPORT playing=1 rec=0 bpm=120.00 ts_num=4 ts_den=4 seq_tick=720 seq_len=3840 ts_us=184920312 epoch=3
CLIP col=0 row=0 state=4 tick=720 len=3840 loop_len=0
CLIP col=1 row=2 state=4 tick=240 len=1920
END count=2
```

- Always emits the `TRANSPORT` line first (even when stopped, where `END count=0` follows).
- Emits one `CLIP` line per track that currently has an active (playing or queued) clip. Zero RB-tree traversal.

### Errors

- `ERR pos_unavailable` — active profile does not yet have a verified position source.
- `ERR clip_out_of_range` — `col >= cols`.
- `ERR mpc_not_ready` / `ERR ui_thread_timeout` — standard bridge errors.

## Smallest-possible spike plan

### Step 1 — Offline binary mapping (no MPC contact)

Using the already-extracted `/usr/bin/MPC` binaries kept outside git (`~/mpc-fw/`), starting with Gen 1 `3.10.1.12`:
1. Inspect remaining `MpcClipLanes` vtable slots (around slots 0–25) and xrefs from Clip Matrix UI progress rendering to find the clip playhead/progress getter.
2. Inspect `Root`, `Project`, and `Sequence` methods/fields to locate `playing`, `rec`, `seq_tick`, `bpm`, and time signature.
3. Confirm whether the getters are UI-thread-safe and whether any new hook is needed (target: **0 new hooks**).

### Step 2 — Minimal spike & hardware verification on Gen 1 MPC One

1. Add optional profile fields (`rva_clip_pos`, transport offsets) gated so `0` cleanly returns `ERR pos_unavailable`.
2. Add `CB_CMD_POS` to `src/proto.{h,c}`, `src/bridge.c`, and `mpc-clip-ctl pos [col]`, plus host unit tests in `test/test_proto.c`.
3. Ask before deploying to the MPC, then verify 5 cases live via `mpc-clip-ctl`:
   - Main (`row=0`) following sequence (`loop_len=0`) in 4/4 and non-4/4.
   - Main (`row=0`) with independent track loop (`loop_len=1920` inside a 3840-tick sequence) — verify exact wrap phase.
   - Clip Matrix (`row>=1`) launched on bar 2 of a 4-bar sequence with a 3-bar loop — verify clip-local tick and wrap.
   - Queued launch, queued stop, transport stop/jump, and project switch (`epoch` bump).
   - Measure round-trip latency and `ts_us` jitter at 20 Hz polling during playback.

### Step 3 — Gen 2 `3.10.1.12` port & community check

1. Locate the matching RVAs/offsets in Gen 2 `3.10.1.12` (`src/profiles.c`).
2. Run host tests and both Docker cross-builds (`./build_armhf.sh`, `./build_aarch64.sh`).
3. Share a test build with sd88me to validate `POS` on MPC Live III alongside `MPC-ForceLink`.

## Effort estimate

- **Offline mapping (Gen 1 + Gen 2):** 0.5–1.5 days if a UI-safe `MpcClipLanes` / `Transport` accessor exists.
- **Bridge protocol, tests, CLI, and Gen 1 hardware verification:** 1 day.
- **Audio-thread seqlock fallback (only if Tier 1/2 fail):** +2–3 days plus extra ARM32/AArch64 concurrency testing.

---

## Step 1 Offline Mapping Results (`3.10.1.12`, Gen 1 armhf & Gen 2 aarch64)

Verified statically against both extracted `/usr/bin/MPC` binaries kept outside git (`~/mpc-fw/MPC-gen1`, Build ID `851d050eb03ce0b8663aaa572b2599813cbf53d4`; `~/mpc-fw/MPC-gen2`, Build ID `8b28179d89277a5f73c30be90740766e6166b837`). No firmware bytes are included here — only mapped RVAs, offsets, and thread-ownership notes.

### Object graph reachable from existing `MpcClipLanes*` (`lanes`)

All objects below are reachable from `lanes` (`rva_lanes_vptr`: `0x06dec620` Gen 1 / `0x07b5d298` Gen 2) with **zero new hooks**:

| Field / Function | Gen 1 (`armhf`) | Gen 2 (`aarch64`) | Type / Meaning |
|---|---|---|---|
| `off_lanes_sequencer` | `lanes + 0x1a8` | `lanes + 0x348` | `Sequencer*` |
| `rva_sequencer_vptr` | `0x06e76e6c` | `0x07c6c698` | `Sequencer` vtable pointer RVA |
| `off_seq_clip_players` | `seq + 0x3f4` | `seq + 0x788` | `ClipPlayers*` |
| `rva_clip_players_vptr` | `0x06df9d14` | `0x07b78220` | `ClipPlayers` vtable pointer RVA |
| `off_seq_transport` | `seq + 0x3fc` | `seq + 0x798` | Transport / engine (`+0xd8` Gen 1 / `+0x148` Gen 2: `double` live effective BPM; `+0x258` Gen 1 / `+0x430` Gen 2: `uint32_t` transport state `0`=stopped, `1`=playing, `2`=recording/overdub) |
| `off_seq_clock` | `seq + 0x400` | `seq + 0x7a0` | Clock (`+0xa8` Gen 1 / `+0x130` Gen 2: `int64_t` live sequence tick at 960 PPQ) |
| `off_seq_timesig` | `seq + 0x2e8` | `seq + 0x5c0` | Current `TimeSignature*` (`+0x78` Gen 1 / `+0xe0` Gen 2: `int32_t` `ts_num` beats/bar; `+0x7c` Gen 1 / `+0xe4` Gen 2: `int32_t` `ticks_per_beat`, so `ts_den = 3840 / ticks_per_beat`) |
| `rva_seq_get_now_tick` | `0x01ff99cc` | `0x02479140` | `int64_t(Sequencer*)` — reads clock tick (adding `[seq+0x360]` / `[seq+0x678]` when `[seq+0x210]` / `[seq+0x420]` != 0) |
| `rva_cp_get_clip_tick` | `0x01fdac3c` | `0x0245e3a0` | `int64_t(ClipPlayers*, Track*, uint32_t row)` — exact clip-relative tick (960 PPQ) for Main (`row=0`, `ClipPlayer+0x118 -> +0x60` Gen 1 / `+0x218 -> +0xb8` Gen 2), Clip Matrix (`row>=1`, `ClipPlayer+0x114 -> +0x60` Gen 1 / `+0x210 -> +0xb8` Gen 2), or inactive slot |
| `rva_cp_get_clip_progress` | `0x01fdabb0` | `0x0245e320` | `float(ClipPlayers*, Track*, uint32_t row)` — normalized `0.0..1.0` progress |
| `rva_cp_is_clip_playing` | `0x01fdaa18` | `0x0245e1b0` | `bool(ClipPlayers*, Track*, uint32_t row)` — checks `row == active_row` (`+0x50` Gen 1 / `+0xa0` Gen 2) and cursor playing flag (`+0x44` Gen 1 / `+0x88` Gen 2) |
| Sequencer queue & enqueue | `queues + 0x100`, `0x02d71ba4` | `queues + 0x1e0`, `0x030b6240` | `ThreadQueues` Sequencer/Audio queue sub-object and enqueue helper |

### Critical threading finding

Every caller of `ClipPlayers::getClipTick` (`0x01fdac3c` / `0x0245e3a0`) and `ClipPlayers::getClipProgress` (`0x01fdabb0` / `0x0245e320`) in `/usr/bin/MPC` — including `MpcClipLanes` and `NowPosition` — dispatches a short task onto MPC's **Sequencer/Audio queue** (`ThreadQueues + 0x100` Gen 1 / `+0x1e0` Gen 2), reads the tick/progress there, and posts the result back to the UI queue (`ThreadQueues + 0x04` Gen 1 / `+0x08` Gen 2).

Reason: `ClipPlayers` holds two `std::list<ClipPlayer>` (`+0xa0`/`+0xac` Gen 1, `+0x140`/`+0x158` Gen 2) owned by the Sequencer/Audio thread (mutated on track add/delete and project switch), and 64-bit ticks (`+0x60`/`+0xa8` Gen 1, `+0xb8`/`+0x130` Gen 2) are written on that thread (which would also tear on 32-bit ARM32 Gen 1 if read unsynchronized).

**Recommended zero-new-hook execution design for Step 2:**
- From `execute_on_ui_thread()`, enqueue a tiny, bounded, lock-free sampler onto MPC's own Sequencer queue (`ThreadQueues + 0x100` / `+0x1e0` — **0 new hooks**), which calls `rva_seq_get_now_tick` + `rva_cp_get_clip_tick` for the requested track(s) and writes a flat `CbPosSnapshot` struct before setting an atomic `done` flag.
- Verify on hardware that enqueueing from the UI thread never stalls during playback or stop, and measure round-trip latency.

