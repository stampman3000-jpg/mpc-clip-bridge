# MPC Hardware Test Plan — v1.2.0 (`meta` + `launch`)

Short manual checklist for verifying the `1.2.0` (`clip-meta-launch`) build on a Gen 1 MPC One (and later Gen 2). Save your project first.

## Setup

1. Load a Clip Matrix project with at least **2 tracks** (`col=0`, `col=1`) set to distinct track colours, and at least **2 populated Clip Matrix rows** (`row=1`, `row=2`) with distinct scene names/colours, plus at least **1 empty slot** (e.g. `col=1 row=3`) and **1 empty row** (e.g. `row=4`).
2. Set CLI shortcut over SSH:
   ```sh
   CTL=/data/mpc-addins/clip-bridge/mpc-clip-ctl
   ```

## 1. Handshake & capabilities

```sh
$CTL hello
```

- Expect `OK proto=2 fw=3.10.1.12 caps=native_clips_rw,tracks,epoch,set_len,pos,meta,launch ... ready=1`.
- Note `epoch=<E>`, `cols=<C>`, `rows=<R>`.

## 2. Track & scene metadata (`,meta`)

```sh
$CTL tracks
$CTL scenes
```

- `TRACKS`: every track line ends with `color=<rrggbb>` matching the MPC track colour picker.
- `SCENES`: lists `SCENE row=0 ...` through the active scenes with names and `color=<rrggbb>` matching the Clip Matrix scene headers (unset scenes show `000000`).

## 3. Clip & row launch, stop, and stop-all (`,launch`)

```sh
# Launch scene / row 1 (all clips in row 1 should queue/start with native quantisation)
$CTL launch 1
# Expect: OK row=1

# Launch scene / row 2
$CTL launch 2
# Expect: OK row=2

# Launch a single clip at row 1, col 0 (col 1 stays on row 2)
$CTL launch 1 0
# Expect: OK row=1 col=0

# Stop only column 0 (column 1 keeps playing)
$CTL stop 0
# Expect: OK col=0

# Stop all clips
$CTL stop-all
# Expect: OK
```

- Confirm native Clip Launch Quantisation is respected on each transition.
- Confirm the MPC Clip Matrix UI updates playing/stopped states cleanly and Undo history is unaffected.

## 4. Bad-input & safety checks (must never crash)

```sh
# Out-of-range row / column
$CTL launch 99          # Expect: ERR clip_out_of_range
$CTL launch 1 99        # Expect: ERR clip_out_of_range
$CTL launch 128         # Expect: ERR usage: LAUNCH <row> [col] [if_epoch=<u32>]
$CTL launch -1          # Expect: ERR usage: LAUNCH <row> [col] [if_epoch=<u32>]
$CTL stop 99            # Expect: ERR clip_out_of_range
$CTL stop -1            # Expect: ERR usage: STOP <col> [if_epoch=<u32>]

# Empty slot and empty row (adjust row/col to match an empty slot in your project)
$CTL launch 3 1         # Expect: ERR no_clip_at_slot
$CTL launch 4           # Expect: ERR no_clip_at_slot

# Epoch guard checks (stale epoch must be rejected without launching or stopping)
$CTL launch 1 if_epoch=999      # Expect: ERR epoch_mismatch
$CTL launch 1 0 if_epoch=999    # Expect: ERR epoch_mismatch
$CTL stop 0 if_epoch=999        # Expect: ERR epoch_mismatch
$CTL stop-all if_epoch=999      # Expect: ERR epoch_mismatch
```

## 5. Regression check (`POS` + existing commands)

```sh
$CTL launch 1
$CTL pos
$CTL pos 0
$CTL list
$CTL stop-all
```

- Confirm `POS` and `POS 0` still report live `playing=1`, `bpm`, `seq_tick`, and clip-local `tick` while row 1 is playing, and `LIST` still shows `state=4` / `state=2` and `loop_len=` on `row=0`.
