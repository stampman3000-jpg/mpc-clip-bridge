# Clip playhead feasibility

The `3.10.1.12` profiles expose clip state, playback length, and independent track loop length through `LIST`. A playhead needs the active playback slot and the current tick relative to the start of its loop. The bridge profile fields cover clip data and selection. A live position source still needs to be verified. [Bridge profiles](../src/profiles.h), [LIST protocol](PROTOCOL.md#list)

## Where to look

The MPC playback scheduler likely tracks a cursor for each active track or launched clip. Trace the Clip Matrix progress display to see whether MPC already supplies the UI with a playback snapshot. For Main clips, verify how phase is computed when a track follows the sequence and when it has an independent loop. Check queued launches, loop wrap, transport jumps, and sequence changes, which can each affect the relationship between the transport tick and the clip's local tick.

## Threading and lifetime

A direct read from the bridge socket thread would require a thread-safe accessor or a synchronized snapshot with a verified lifetime. A raw pointer to a live project object can become stale on a project switch, and the audio scheduler may update position independently of the UI. On ARM32, a concurrent read of a 64-bit tick can also tear.

If MPC already has a UI-safe accessor, sample it with the existing UI dispatch path used by `LIST`, and send a copy of the resulting values back to the socket thread. Check that the slot, tick, and length come from the same playback state. Keep the work bounded per track so polling has minimal impact on edits and UI responsiveness. A position owned by the audio engine would need an existing coherent snapshot or a separately verified publication path. Keep socket I/O, allocation, and blocking waits off the audio thread. [Current UI dispatch and socket thread](../src/bridge.c)

## Protocol sketch

Advertise `pos` in `HELLO caps=` on profiles with a validated position source. `track` uses the same zero-based index as `LIST col`. Return the active row, a clip-relative `tick` at 960 PPQ, the effective `len`, and the raw `state` in one sample. For Main, `loop_len=0` keeps the meaning it has in `LIST`. Other rows can omit `loop_len`. Include `epoch` so the client can discard a sample from a previous project.

```text
POS track=0
OK POS track=0 row=0 tick=720 len=3840 loop_len=3840 state=4 epoch=3
```

Use `ERR pos_unavailable` when there is no current playback sample. `HELLO rev` tracks clip and selection changes, so playback needs separate polling while the playhead is visible. Measure dispatch and round-trip latency before setting a poll rate or interpolating between samples. If interpolation is needed, timestamp samples at capture and reset the estimate on a loop wrap, launch, stop, or project change.

## Effort estimate

Allow one to two days to identify the source and verify its timing and lifetime on one build. Allow another one to two days for protocol and client work, tests, and checks on both architectures if there is a UI-safe accessor. An audio-side publication path would need a separate estimate. Hardware checks should cover both Main loop modes, launched clips, project and sequence changes, and background polling during playback.
