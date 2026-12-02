# Clip Bridge Next-Rung Plan: Params (Hydra Foundation), Clip Launch, Metadata & Notifications

Engineering plan for the next milestones after v1.1.0 (`POS` / `POS <col>`), aimed at two concrete goals:
1. **Hydra-style cross-track parameter modulation** — letting an external clock/modulator plugin or daemon move any plugin or track parameter cleanly across tracks.
2. **Renoise-style clip sequencing in TrackBoy** — launching/stopping clips and scenes, reading clip/track cosmetics, and reacting to MPC changes without 5 Hz polling.

All binary findings below come from static analysis of `~/mpc-fw/MPC-gen1` (Gen 1 `3.10.1.12`, armhf, Build ID `851d050eb03ce0b8663aaa572b2599813cbf53d4`) with cross-checks against `~/mpc-fw/MPC-gen2` (Gen 2 `3.10.1.12`, aarch64). No firmware bytes are included.

---

## Recommended Build Order

Build from lowest risk to highest leverage, keeping **0 new hooks** throughout:

1. **Rung 1 — Clip & Track Metadata (read-only):** Extend `TRACKS` (`color`, `mute`, `solo`) and `LIST` (`color`, `name`) + `SCENES`. Pure struct reads on already-mapped pointers; zero risk.
2. **Rung 2 — Clip Launch & Stop (`LAUNCH`, `STOP`, `STOP_ALL`, `LAUNCH_ROW`):** Unlocks TrackBoy Renoise-style pattern/scene sequencing using the exact `Sequencer`/`ClipPlayers` methods `MpcClipLanes` already calls.
3. **Rung 3 — Change Notifications (`WATCH`):** Pure bridge C code on top of existing `(epoch, rev, sel_col, sel_row, seq_mode)`; zero new reverse-engineering, eliminates 5 Hz `HELLO` polling.
4. **Rung 4 — Parameter Discovery & Read (`PARAMS`, `GET_PARAM`):** Read-only listing and value reads for `PluginProgram`, Track 4× `InsertEffect` slots, and `Track`/`Mixable` mixer values.
5. **Rung 5 — Parameter Write & Hydra Modulation (`SET_PARAM`, `SET_PARAM_BATCH`):** Non-undoable real-time parameter writes for Hydra-style modulation, with explicit rate/batching rules and lifetime guards.

---

## Feature 1 (Centerpiece): Plugin & Track Parameter Get/Set (`PARAMS`, `GET_PARAM`, `SET_PARAM`, `SET_PARAM_BATCH`)

### 1. Where it lives in `/usr/bin/MPC` (static analysis)

MPC exposes two complementary parameter systems:

#### A. Hosted Plugins (`PluginProgram` synths + Track 4× `InsertEffect` slots)
- **`PluginProgram`** (`rva_pluginprogram_vptr = 0x06ea0488` Gen 1 / `0x07cbe9f0` Gen 2, reached via `Track + off_track_program`) embeds an **`InsertEffect`** sub-object at **`PluginProgram + 0x1ad0`** (Gen 1, confirmed at `PluginProgram` vtable slot 32 `0x028f8c60`: `add r3, r0, #0x1ac0; add r3, r3, #0x10; bl 0x027c5628`).
- **`InsertEffect`** (`vtable 0x06e9c89c` Gen 1) is the unified wrapper around JUCE's `juce::AudioPluginInstance` (`0x06e1f48c`, subclass of `juce::AudioProcessor`). Its vtable pairs every parameter method for **unfiltered** (`slot 51 / +0xcc`) vs. **MPC-UI-filtered** (`slot 52 / +0xd0`) `AudioPluginInstance` access:

| `InsertEffect` vtable slot | Gen 1 RVA | Underlying JUCE `AudioProcessor` call / role |
|---|---|---|
| Slot 51 (`+0xcc`) | `0x01aeb3e8` | `std::shared_ptr<juce::AudioPluginInstance> getPluginInstance()` (unfiltered — **use this for stable 0-based indices**) |
| Slot 52 (`+0xd0`) | `0x01ebdbe8` | `std::shared_ptr<juce::AudioPluginInstance>` (filtered via `AudioPluginInstanceWithFilteredParameters`, `0x06e7475c`) |
| Slot 12 (`+0x30`) | `0x027c5628` | `int getNumParameters()` -> calls `AudioProcessor` vtable `+0x60` |
| Slot 14 (`+0x38`) | `0x027c7c54` | Bounds-checked parameter check (`idx >= 0 && idx < getNumParameters()`) |
| Slot 16 (`+0x40`) | `0x027c5998` | `float getParameter(int idx)` -> calls `AudioProcessor` vtable `+0x6c` (normalised `0.0..1.0`) |
| Slot 20 (`+0x50`) | `0x027c61b0` | `float getParameterDefaultValue(int idx)` -> calls `AudioProcessor` vtable `+0x74` (fallback `1.0f`) |
| Slot 24 (`+0x60`) | `0x027c6db0` | Parameter metadata / name query on `AudioPluginInstance` |
| Slot 31 (`+0x7c`) | `0x027c4dec` | `setParameter(int idx, float val)` (takes `s0` normalised `0.0..1.0`) |

- **Lifetime safety:** Every `InsertEffect` method acquires a `std::shared_ptr<juce::AudioPluginInstance>` via slot 51 and releases it via `rva_shared_release` (`0x00cc5c34` Gen 1 / `0x0135c6c0` Gen 2 — already mapped in `profiles.h`). Calling through `InsertEffect` (or holding that `shared_ptr`) guarantees the plugin instance cannot be freed mid-call.
- **Gen 2 notes:** Same `InsertEffect` / `PluginProgram` class hierarchy and vtable slot indices (8-byte slots on AArch64, `std::shared_ptr` returned via `x8` sret just like `rva_clip_lookup` in `src/bridge.c`). Exact Gen 2 RVAs and `PluginProgram -> InsertEffect` offset will be resolved from `~/mpc-fw/MPC-gen2` via RTTI (`12InsertEffect`) in the same ~15-minute pass as `POS`.

#### B. Track & Mixer Parameters (`Track` / `Mixable` / `AutomationParameter`)
- Every `Track` (`0x06ea28c8` Gen 1) inherits/owns a **`Mixable`** (`0x06e9cd80`) containing the 4 `InsertEffect` slots and mixer controls (`MixableUILevels`, `MixableUIPanning`, `MixableUISends`, `MixableUIToggles`).
- Discrete Undoable track-parameter writes go through **`SetTrackParameterCommand`** (`0x06e69c78`), keyed by **`AutomationParameter`** enum IDs (registered in `AutomationParameterDetailsRegistry`, `0x06e05a70`) and coalesced on consecutive edits to the same `(track, param_id)` (`0x01aec190`).
- Continuous modulation must **not** go through `SetTrackParameterCommand` (to avoid flooding Undo). Instead, address mixer parameters via `Mixable`'s direct setters or `AutomationParameterSettable` (`0x06ea091c`).

### 2. Threading & hooks (0 new hooks)
- **Listing & Read (`PARAMS`, `GET_PARAM`):** Run on the UI thread via existing `HOOK_UI_DRAIN` (`PerThreadQueues::dispatch`, depth 0). JUCE `AudioProcessor` parameter metadata (`getNumParameters`, `getName`, `getText`, `getParameter`) is safe on the UI thread while holding the `std::shared_ptr<AudioPluginInstance>`.
- **Write (`SET_PARAM`, `SET_PARAM_BATCH`):**
  - **Phase 1 (0 new hooks):** Execute via `HOOK_UI_DRAIN` (UI thread) calling `InsertEffect::setParameter` (slot 31) — or, if hardware testing shows any plugin requires Sequencer-thread writes, dispatch via MPC's own Sequencer queue (`ThreadQueues + 0x100` Gen 1 / `+ 0x1e0` Gen 2, still **0 new hooks**).
  - **Phase 2 (future, only if >30 Hz modulation is needed):** Shared-memory lock-free modulation table applied from a 4th audio-thread hook. Explicitly deferred until Phase 1 proves real demand.

### 3. Addressing, listing, rate limits & smoothing

- **Addressing (`<col> <slot> <param>`):**
  - `<col>`: 0-based track index (same as `TRACKS col=` and `POS`).
  - `<slot>`: `prog` (track's `PluginProgram` synth), `fx0`..`fx3` (track's 4 insert FX slots), or `mix` (track mixer).
  - `<param>`: for `prog` / `fx0..fx3`, 0-based integer parameter index into the **unfiltered** `AudioPluginInstance` (stable even if MPC's UI filter hides a param). For `mix`, fixed names: `vol`, `pan`, `mute`, `solo`, `send0`..`send3`.
  - **Values:** Always normalised `float` in **`0.0` .. `1.0`** (clamped by bridge; `mute`/`solo` accept `0` or `1`). Display strings (`text="1.24 kHz"`) are informational only on read.
- **Proposed protocol commands** (advertise `,params` in `HELLO caps=` when verified):

```text
# List parameters for a track's synth or insert FX (paginated with optional offset/limit)
PARAMS <col> <slot> [offset] [limit]
PARAM idx=0 val=0.5000 def=0.5000 name="Filter Cutoff" text="1.24 kHz"
PARAM idx=1 val=0.2500 def=0.0000 name="Resonance" text="25%"
END count=2 total=128

# Read one parameter
GET_PARAM <col> <slot> <param>
OK col=1 slot=prog param=0 val=0.5000 text="1.24 kHz" epoch=3

# Write one parameter (non-undoable realtime by default; optional if_epoch)
SET_PARAM <col> <slot> <param> <val> [if_epoch=<u32>]
OK col=1 slot=prog param=0 val=0.7500

# Batched Hydra modulation write (up to 64 targets in ONE UI/sequencer dispatch)
SET_PARAM_BATCH <N> [if_epoch=<u32>]
<col> <slot> <param> <val>
... (N lines)
OK written=<N'>
```

- **Rate limits for modulation:**
  - On Gen 1 MPC One, live `POS` testing measured `HOOK_UI_DRAIN` round-trips at **~50 ms (~20 Hz)**; Gen 2 is ~16–33 ms (**30–60 Hz**).
  - Using **`SET_PARAM_BATCH`** lets a Hydra modulator drive 8–32 destinations across multiple tracks in a **single** dispatch per frame (~20 Hz on Gen 1, ~30–60 Hz on Gen 2) at <0.5% CPU.
  - Enforce a sanity cap of `64` lines per `SET_PARAM_BATCH` and clamp `val` to `[0.0, 1.0]` (reject `NaN`/`Inf`).
- **Value smoothing — client side, NOT bridge side:**
  - **Do smoothing in the client/modulator**, not in the bridge:
    1. Most hosted synths/FX already smooth continuous DSP parameters internally inside `processBlock()`.
    2. Stepped/discrete parameters (waveform, octave, filter mode, bypass) break if a bridge interpolates intermediate values.
    3. The bridge has no fixed DSP audio tick of its own; bridge-side smoothing would require either a background timer or a 4th audio hook for zero benefit.
    4. The Hydra client knows per-target whether to glide/slew or snap.

### 4. Risks (threading, RT safety, Undo & Automation interaction)
- **Undo pollution:** Direct `InsertEffect::setParameter` bypasses `CommandManager`, so 20 Hz modulation will **not** spam MPC's Undo stack. (If we later add `undo=1` for discrete UI edits, route only that flag through `SetTrackParameterCommand`.)
- **Automation Read vs. Write:**
  - In Automation **Read** (green R), existing clip automation points on the same parameter will overwrite bridge writes on playback — expected.
  - In Automation **Write** (red W), calling `InsertEffect::setParameter` may trigger `InsertEffectAutomationRecorder` (`0x06df8cd0`) to record the modulation into the clip. Must be tested on hardware and documented clearly (could be a feature for baking Hydra modulation!).
- **Plugin unload / project switch:** Guard every `SET_PARAM` / `SET_PARAM_BATCH` with `if_epoch=<u32>`, verify `has_vptr(trk)` and `has_vptr(prog)` on every call, and always hold/release `std::shared_ptr<AudioPluginInstance>` across the call.
- **UI redraw load:** High-rate `setValueNotifyingHost()` can trigger plugin UI repaints if the target plugin's editor is open on screen. Test CPU impact on Gen 1 with the target plugin UI open vs. closed.

### 5. Smallest testable first step & MPC test plan
- **First step (read-only):** Implement `PARAMS <col> prog` and `GET_PARAM <col> prog <idx>` on Gen 1 (using `PluginProgram + 0x1ad0` -> `InsertEffect` slots 12, 16, 24). Zero mutation risk.
- **Second step (write):** Add `SET_PARAM <col> prog <idx> <val>` + `SET_PARAM_BATCH` (slot 31).
- **MPC One test plan for Johnny:**
  1. Load a built-in synth (e.g. Hype or Tubesynth) on Track 2 (`col=1`). Run `mpc-clip-ctl params 1 prog 0 16` -> verify count, names, and values match the touchscreen.
  2. Turn Filter Cutoff on the MPC touchscreen -> re-run `get-param 1 prog <idx>` -> confirm value tracks.
  3. Run `set-param 1 prog <idx> 0.25` then `0.85` while playing -> confirm audible filter sweep, touchscreen knob updates, and **Undo stack is untouched**.
  4. Test Automation **Read** vs. **Write** while sweeping with a 15 Hz `set-param` loop for 30 seconds (with plugin UI open and closed) -> check audio dropouts, CPU, and whether Write records automation.
  5. Switch projects mid-loop with `if_epoch=` -> confirm clean `ERR epoch_mismatch` and zero crash.

---

## Feature 2: Clip Launch, Stop & Scene Launch (`LAUNCH`, `STOP`, `STOP_ALL`, `LAUNCH_ROW`)

*Why:* Lets TrackBoy sequence MPC Clip Matrix slots and scenes the way Renoise sequences patterns, and lets ForceLink act as a full performance launcher.

### 1. Where it lives in `/usr/bin/MPC`
Already located in `MPC-gen1` and `MPC-gen2` right inside `MpcClipLanes` (`0x010266e8..0x010267f8` Gen 1 / `0x0165ade4..0x0165af10` Gen 2):
- **Scene / Row launch:** `Sequencer::launchRow(Sequencer*, uint32_t row, uint8_t immediate)` -> **`0x0200bdd4`** (Gen 1) / **`0x02489be0`** (Gen 2).
- **Stop track:** `ClipPlayers::stopTrack(ClipPlayers*, Track*, uint8_t immediate)` -> **`0x01fdb520`** (Gen 1) / **`0x0245f2a0`** (Gen 2).
- **Stop all clips:** `ClipPlayers::stopAll(ClipPlayers*, 0, 0, 0)` -> **`0x01fda4ac`** (Gen 1) / **`0x0245dc40`** (Gen 2).
- **Single-clip launch:** Next offline lookup in `MpcClipLanes` / `ClipPlayers` (adjacent to `0x01fdb520` / `0x0245f2a0`).

### 2. Threading & hooks (0 new hooks)
- **Important:** `MpcClipLanes` dispatches `launchRow`, `stopTrack`, and `stopAll` onto MPC's **Sequencer queue** (`ThreadQueues + 0x100` Gen 1 / `+ 0x1e0` Gen 2, enqueued via `0x02d71ba4` / `0x030b6240`).
- Because these mutate `ClipPlayer` launch/stop state, we should either call `MpcClipLanes`'s own UI-thread wrapper method (which handles Sequencer-queue posting for us — **0 new hooks, zero C++ queue-struct marshalling!**) or post via `ThreadQueues + 0x100/+0x1e0`. Calling `MpcClipLanes`'s own UI-thread slot from `execute_on_ui_thread()` is strongly preferred because it keeps all of MPC's own quantization and UI-state updates intact!

### 3. Proposed protocol commands (`HELLO caps=...,launch`)
```text
LAUNCH <col> <row> [if_epoch=<u32>]        -> OK
LAUNCH_ROW <row> [if_epoch=<u32>]          -> OK
STOP <col> [if_epoch=<u32>]                -> OK
STOP_ALL [if_epoch=<u32>]                  -> OK
```

### 4. Risks
- Non-undoable transport action (same as tapping a clip pad on the touchscreen).
- Launching an empty slot or out-of-range `(col, row)`: validate `col < cols && row < rows` first; confirm on hardware whether launching an empty slot stops the track or no-ops.
- Respects MPC's global Clip Launch Quantization (bar/beat/immediate); verify `POS` reports queued-launch state cleanly before the bar boundary.

### 5. Smallest testable first step & MPC test plan
- **First step:** Wire `STOP <col>`, `STOP_ALL`, and `LAUNCH_ROW <row>` (already mapped on both Gen 1 and Gen 2), then add single-clip `LAUNCH <col> <row>`.
- **MPC One test plan:** Populate 2 tracks × 2 Clip Matrix rows, trigger `launch-row 1`, `launch-row 2`, `stop 0`, `stop-all` via `mpc-clip-ctl`, and verify quantized transitions + `POS` ticks and `LIST` state transitions (`2`/`4`/queued) match the Clip Matrix screen.

---

## Feature 3: Clip, Track & Scene Metadata (Read-Only)

*Why:* Lets TrackBoy and ForceLink mirror MPC's own track/clip colours, clip/scene names, and mute/solo state.

### 1. Where it lives in `/usr/bin/MPC`
- **Track colour** (`MpcClipLanes` slot 41): `*(uint32_t*)(Track + 0x618)` (Gen 1, `0x010272f0`) / `Track + 0xba8` (Gen 2, `0x0165b940`).
- **Scene / Row colour** (`MpcClipLanes` slot 44): `clip_pool->scenes[row] + 0x24` (Gen 1, stride `136`, `0x01027280`) / `+ 0x44` (Gen 2, stride `224`, `0x0165b8c0`).
- **Track mute / solo / arm & Clip name / colour:** Adjacent fields on already-mapped `Track*` (`MixableUIToggles`, `0x06df13dc`) and `Clip*` (`0x06e9b394`) — ~30 min offline mapping pass.

### 2. Threading & hooks (0 new hooks)
- 100% read-only UI-thread reads inside existing `TRACKS`, `LIST`, and new `SCENES` handlers.

### 3. Proposed protocol extensions (`HELLO caps=...,meta`)
- Backward-compatible trailing `key=value` fields (existing parsers ignore unknown keys):
  - `TRACK col=0 type=plugin name="Bass" plugin="Hype" color=00a8ff mute=0 solo=0`
  - `CLIP col=0 row=1 state=4 notes=12 len=3840 sel=0 color=ff6600 name="Chorus"`
  - `SCENES` -> `SCENE row=1 name="Intro" color=ff6600` ... `END count=<k>`

### 4. Risks
- Very low (read-only). Sanitise JUCE strings with existing `read_juce_str()` (strips control chars and `"`).

### 5. Smallest testable first step & MPC test plan
- **First step:** Add `color=` to `TRACKS` (already mapped on both Gen 1 and Gen 2!) and verify hex colour matches MPC's track colour picker on 3 tracks with different colours.

---

## Feature 4: Change Notifications (`WATCH`)

*Why:* Replaces 5 Hz `HELLO` polling in TrackBoy and ForceLink with instant (<20 ms) push notifications when clips, selection, or playback state change.

### 1. Where it lives in `/usr/bin/MPC`
- **Zero new binary reverse-engineering required.** `src/bridge.c` already computes `(epoch, rev, sel_col, sel_row, seq_mode)` in `update_epoch_and_rev()` inside `HOOK_UI_DRAIN`!

### 2. Threading & hooks (0 new hooks)
- When at least one client is in `WATCH` mode, `server_main()` checks a lightweight dirty flag / runs the existing cheap `HELLO` fingerprint at ~10–20 Hz (only when `WATCH` clients exist) and writes an `EVENT` line to subscribed sockets using non-blocking per-client send buffers (drop/close slow consumers so the server thread never stalls).
- Dedicated `WATCH` mode on a client's connection (clients open a second Unix socket for `WATCH` while keeping their primary connection strict request/response — 100% backward-compatible with `proto=2`!).

### 3. Proposed protocol (`HELLO caps=...,watch`)
```text
WATCH
OK watching
EVENT epoch=3 rev=14 sel_col=1 sel_row=0 seq_mode=1
EVENT epoch=3 rev=15 sel_col=1 sel_row=2 seq_mode=0
```

### 4. Risks
- **Slow-consumer blocking:** Must use non-blocking `send()` with a small ring buffer (or drop stale `EVENT`s since clients only care about the latest `(epoch, rev, sel)`).
- **Client slot limit:** Currently `CB_MAX_CLIENTS = 8`; bump to `16` so TrackBoy + ForceLink + `mpc-clip-ctl` can each hold a command + watch socket comfortably.

### 5. Smallest testable first step & MPC test plan
- **First step:** Implement `WATCH` in `src/bridge.c` + `mpc-clip-ctl watch` + host unit test in `test/test_proto.c`.
- **MPC One test plan:** Run `mpc-clip-ctl watch` over SSH while tapping tracks, switching Main/Clip Matrix, and editing notes on the MPC touchscreen -> verify immediate `EVENT` lines, zero dropped edits, and clean disconnect on Ctrl-C.
