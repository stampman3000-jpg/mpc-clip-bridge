# mpc-clip-bridge Feature Roadmap

Planning menu for features beyond v1.1.0 (`HELLO`, `TRACKS`, `LIST`, `POS`, `READ`, `WRITE`, `WRITE_BATCH`, `REPLACE`, `DELETE`, `CLEAR`, `SET_LEN`).

See [docs/PARAMS-PLAN.md](PARAMS-PLAN.md) for the detailed static-analysis map, protocol design, threading model, and test plans for Rungs 1–5 (metadata, clip launch/stop, `WATCH` notifications, and plugin/track parameter get/set for a Hydra-style modulator).

Every candidate is evaluated against:
- **Usefulness** to tracker, step-sequencer, and future modulator plugins (TrackBoy, MPC-ForceLink, and others)
- **Effort** (reverse-engineering + C implementation + Gen 1 & Gen 2 profiles + tests)
- **Risk** (hook count, threading safety, Undo/save hygiene, firmware portability)
- **Reachability** based on what `src/profiles.h` and `src/bridge.c` already reach today:
  - **Shipped** — implemented and verified on Gen 1 hardware
  - **Confirmed** — object/fields already mapped in `profiles.h` or verified statically in `MPC-gen1` / pure bridge code
  - **Likely** — lives on an object we already hold (`Root`, `Project`, `Sequence`, `Track`, `Clip`, `MpcClipLanes`, `PluginProgram`, `DrumProgram`, `InsertEffect`) or in the same RB-tree
  - **Speculative** — requires unmapped subsystems or a new real-time audio-thread hook

---

## Ranked Roadmap

| Rank | Feature | R/W | Usefulness | Effort | Risk | Reachability | Undo & Safety Fit |
|---:|---|---|---|---|---|---|---|
| **—** | **Clip & sequence playhead + transport read (`POS`)** | Read | **Very High** | Done | Low | **Shipped (v1.1.0)** | Read-only; 0 new hooks. Verified live on Gen 1 MPC One; Gen 2 packaged. See [PLAYHEAD.md](PLAYHEAD.md). |
| **1** | **Track & scene metadata: names & colours (`TRACKS`, `SCENES`)** | Read | **High** | Done | Very Low | **In 1.2.0 (untested)** | Read-only field reads on `Track*` (`+0x618` / `+0xba8` colour) and `clip_pool` scenes (`+0x10`/`+0x20` name, `+0x24`/`+0x44` colour). 0 new hooks. Cap `,meta`. See [TEST-1.2.md](TEST-1.2.md). |
| **2** | **Clip launch & stop (`LAUNCH <row> [col]`, `STOP <col>`, `STOP_ALL`)** | Write | **Very High** | Done | Low–Med | **In 1.2.0 (untested)** | Non-undoable transport action via `MpcClipLanes` UI wrappers (slots 16, 35, 36, 37; 0 new hooks). Strict index/slot validation + `if_epoch`. Cap `,launch`. See [TEST-1.2.md](TEST-1.2.md). |
| **3** | **Change notifications (`WATCH` on `rev` & selection)** | Read | **Med–High** | Low–Med | Low | **Confirmed** | Pure bridge C code on top of existing `epoch`/`rev`/`sel_col`/`sel_row`; 0 new hooks. Dedicated watch connection keeps `proto=2` clients intact. See [PARAMS-PLAN.md](PARAMS-PLAN.md). |
| **4** | **Plugin & track parameter discovery, get & batched set (`PARAMS`, `GET_PARAM`, `SET_PARAM`, `SET_PARAM_BATCH`)** | R / W | **Very High** (Hydra foundation) | Med | Med | **Confirmed** | `PluginProgram + 0x1ad0` embeds `InsertEffect` (`shared_ptr<juce::AudioPluginInstance>` via slot 51; slots 12/16/24/31). Direct writes bypass Undo; client-side smoothing; ~20–60 Hz batched via 0 new hooks. See [PARAMS-PLAN.md](PARAMS-PLAN.md). |
| **5** | **Selected pad / pad bank + Drum pad names (`PADS <col>`, extend `HELLO`)** | Read | **High** | Low–Med | Low | **Confirmed** (track/clip) / **Likely** (pad) | `sel_col`, `sel_row`, `seq_mode` are **already shipped** in `HELLO`. Selected pad & kit names live on `DrumProgram*` (already mapped via `rva_drumprogram_vptr`). |
| **6** | **Sequence list & switching (`SEQS`, `SET_SEQ`)** | R / W | **High** | Low–Med | Low–Med | **Likely** | Read (`SEQS`) is pure UI-thread read from `Project` (`off_project_cur_sequence` already mapped). Write (`SET_SEQ`) is a non-undoable transport/UI action; guard with `if_epoch`. |
| **7** | **Track mixer read & write (`MIXER`, `SET_MUTE`, `SET_MIXER`)** | R / W | **Med–High** | Med | Low (R) / Med (W) | **Likely** | Reads via `Track`/`Mixable` are safe UI-thread reads. Discrete writes can use `SetTrackParameterCommand`; continuous modulation bypasses Undo. |
| **8** | **Transport control & tempo write (`TRANSPORT play/stop/rec`, `SET_TEMPO`)** | Write | **Med** | Low–Med | Med | **Likely** | Play/stop/rec is non-undoable; `SET_TEMPO` should use `CommandFactory` for Undo + `.xpj`. Guard with `if_epoch` & `ready=1`. |
| **9** | **Native Undo / Redo trigger (`UNDO`, `REDO`)** | Write | **Med** | Low | Low–Med | **Confirmed / Likely** | `off_lanes_command_manager` (`CommandManager*`) is **already mapped** in `profiles.h`. |
| **10** | **Clip automation / CC events in RB-tree (`READ_AUTO`, `WRITE_AUTO`)** | R / W | **High** (trackers/p-locks) | Med | Med | **Likely** | Lives in the exact same `UnsafeSequenceEventList` RB-tree (`bridge.c` currently filters `type == 3` for notes) and uses the same `ModifySequenceEventListCommand` Undo path. |
| **11** | **Audio-rate cross-track modulator path (>30 Hz / buffer-accurate)** | Write | **High** (Phase 2 Hydra) | **High** | **High** | **Speculative** | Needs a 4th hook on the audio thread + lock-free shared-memory modulation table + `epoch`/lifetime guard. Only pursue if Rung 4 (`SET_PARAM_BATCH` at 20–60 Hz) isn't fast enough. |

---

## Feature Notes & Design Details

### 1. Playhead & Transport Read (`POS`)
Full design and spike plan in [docs/PLAYHEAD.md](PLAYHEAD.md). Ship read-only first; keep `pos` capability-gated in `HELLO caps=`.

### 2. Clip Launch & Stop (`LAUNCH`, `STOP`, `LAUNCH_ROW`)
TrackBoy already maps Patterns 2–8 to Clip Matrix rows 1–7, and MPC-ForceLink is a step sequencer / clip controller. Being able to trigger a clip (`LAUNCH <col> <row>`), stop a track (`STOP <col>`), or trigger a scene (`LAUNCH_ROW <row>`) turns the bridge from a clip editor into a full performance surface. `MpcClipLanes` is the Clip Matrix controller, so launch/stop methods are likely vtable slots right alongside `rva_clip_state` (slot 4) and `rva_clip_create` (slot 10).

### 3. Metadata (Mute/Solo/Colours/Names)
All read-only, zero new hooks. Extend `TRACKS` with optional trailing `key=value` fields (`mute=0 solo=0 color=RRGGBB`) and `LIST` with `name="..." color=RRGGBB` — existing clients that parse by `key=` stay 100% backward-compatible.

### 4. Selected Track / Clip / Pad (UI Follow)
- **Already shipped:** `HELLO` already returns `sel_col`, `sel_row`, and `seq_mode`.
- **Next:** Add `sel_pad` / `sel_bank` (for Drum/Keygroup tracks) and `PADS <col>` to return pad names (e.g. `"Kick 808"`, `"Snare"`) from `DrumProgram`. Huge quality-of-life win for drum step sequencers.

### 5. Sequence List & Switching
`Project` already exposes `off_project_cur_sequence`, and `Sequence` already exposes `off_sequence_length`. Exposing `SEQS` (`SEQ idx=0 name="..." len=3840 bpm=120.00 active=1`) is low-risk read-only work. `SET_SEQ <idx> [mode=immediate|queued]` enables song-arranger plugins.

### 6. Change Notifications (`WATCH` / `SUB`)
Today TrackBoy polls `HELLO` at ~5 Hz to detect `rev` changes. Adding a `WATCH` command (client switches that connection into read-only event stream mode, or opens a second connection) lets the bridge push `EVENT epoch=<e> rev=<r> sel_col=<c> sel_row=<r> seq_mode=<m>` whenever `rev` changes — zero new hooks required, just a lightweight non-blocking write queue in `server_main()`.

### 7. Track Mixer Values (Volume, Pan, Sends)
- **Read (`MIXER [col]`):** Safe UI-thread read of channel strip parameters.
- **Write (`SET_MIXER`):** Distinguish discrete user edits (go through Undo / `CommandFactory`) from continuous automation/modulation (must NOT flood MPC's Undo stack).

### 8–9. Transport Control, Tempo Write & Native Undo/Redo
- Transport play/stop/rec is non-undoable; `SET_TEMPO` should use `CommandFactory`.
- `CommandManager*` is already in `CbProfile` (`off_lanes_command_manager`), making `UNDO` / `REDO` cheap to verify once needed.

### 10–12. Groundwork for a Future Cross-Track Modulator
A cross-track modulator (e.g. an LFO/envelope/step-modulator plugin on Track A modulating a synth filter on Track B) has **three distinct tiers**, and it pays to build them in order:

1. **Tier A — Parameter Discovery & UI-rate Get/Set (`PARAMS`, `GET_PARAM`, `SET_PARAM`):**
   - `PluginProgram` already contains a `juce::PluginDescription` at `off_pluginprog_name`, meaning the hosted `juce::AudioPluginInstance` (and its parameter list) is right nearby.
   - Good for: parameter browsers, remote macros, patch randomizers, and inspecting target parameter indices/names/ranges.
   - **Limitation:** Dispatched over the socket to MPC's UI thread (`~16–33 ms` jitter) — too jittery for fast envelopes/LFOs, and must verify it doesn't spam MPC's Undo stack.

2. **Tier B — Native Clip Automation / P-Locks (`READ_AUTO`, `WRITE_AUTO`):**
   - MPC stores clip automation in the **same `UnsafeSequenceEventList` RB-tree** as notes (today `bridge.c` filters for `ev.type == 3`).
   - Writing automation points via `ModifySequenceEventListCommand` gives **sample-accurate** playback by MPC itself, full Undo/Redo, `.xpj` persistence, and **zero new hooks**!
   - Ideal for Elektron-style parameter locks, step-sequenced modulation, and tracker FX columns.

3. **Tier C — Live Real-Time Cross-Track Modulation (Audio-Thread Path):**
   - Needed only for free-running / non-recorded LFOs, audio-rate sidechain/envelope followers, or live MIDI-to-param routing across tracks.
   - Requires:
     1. UI-thread discovery (`PARAMS`) to bind `(epoch, track_col, slot, param_idx)` to a validated target.
     2. A **shared-memory lock-free modulation table** (e.g. `/dev/shm/mpc-mod-...` or fixed slot array) written by the modulator plugin's audio callback without syscalls.
     3. A **4th hook on MPC's audio/process path** that applies active modulation deltas before target plugin `processBlock()`, guarded by `epoch` + plugin-instance lifetime so unloading a track or switching projects can never dangle.
   - **Recommendation:** Treat Tier C as a separate milestone after Tiers A & B are proven solid on both Gen 1 and Gen 2.
