#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Run the SDK against the addin codec and scripted AF_UNIX peers."""

import select
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path


NOTE = b"NOTE tick=0 note=60 vel=100 len=120 prob=100\n"
UNREADY = (b"OK proto=2 fw=3.10.1.12 caps=native_clips_rw,tracks,epoch,set_len "
           b"epoch=0 rev=0 ready=0 cols=0 rows=0 sel_col=-1 sel_row=-1 seq_mode=0\n")


def exchange(peer, request, reply):
    assert peer.readline() == request
    peer.write(reply)


def script(scenario, peer):
    if scenario == "timeout":
        assert peer.readline() == b"READ 0 1\n"
        # Each line arrives within the timeout. The whole response takes longer.
        for _ in range(12):
            peer.write(NOTE)
            time.sleep(0.04)
        peer.write(b"END count=12\n")
    elif scenario == "unready":
        exchange(peer, b"HELLO\n", UNREADY)
        exchange(peer, b"READ 0 1\n", b"ERR mpc_not_ready\n")
    elif scenario == "unsupported":
        exchange(peer, b"HELLO\n", b"OK proto=3\n")
    elif scenario == "fragmented":
        assert peer.readline() == b"HELLO\n"
        for part in (b"OK fw=3.10.1.12 epoch=4294", b"967295 rev=0 ready=1 sel_col=0 ",
                     b'sel_row=0 seq_mode=1 extra="a b" caps=native_clips_rw,future_cap',
                     b" cols=1 rows=1 proto=2\r", b"\n"):
            peer.write(part)
            time.sleep(0.01)
        exchange(peer, b"READ 0 0\n",
                 b"NOTE len=120 tick=9223372036854775807 note=60 vel=99 prob=100\nEND count=1\n")
    elif scenario == "bad-hello":
        exchange(peer, b"HELLO\n", UNREADY.replace(b"ready=0", b"ready=0 ready=1"))
    elif scenario == "oversized":
        exchange(peer, b"HELLO\n", b"A" * 1024)
    elif scenario == "nul":
        exchange(peer, b"HELLO\n", UNREADY.replace(b"\n", b"\x00tail\n"))
    elif scenario in ("bad-write-count", "short-write-count"):
        assert peer.readline() == b"WRITE_BATCH 0 1 1 if_epoch=7\n"
        exchange(peer, b"60 0 100 120 100\n",
                 b"OK written=2\n" if scenario == "bad-write-count" else b"OK written=0\n")
    else:
        replies = {
            "bad-read-count": NOTE + b"END count=2\n",
            "bad-note": NOTE.replace(b"tick=0", b"tick=9223372036854775808") + b"END count=1\n",
            "truncated": NOTE,
        }
        exchange(peer, b"READ 0 1\n", replies[scenario])


def run(client, scenario, path):
    subprocess.run([client, scenario, path], check=True, timeout=7)


def run_scripted(client, scenario, path):
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        listener.bind(str(path))
        listener.listen(1)
        listener.settimeout(3)
        with subprocess.Popen([client, scenario, path]) as process:
            try:
                conn, _ = listener.accept()
                with conn:
                    conn.settimeout(3)
                    with conn.makefile("rwb", buffering=0) as peer:
                        try:
                            script(scenario, peer)
                        except (BrokenPipeError, ConnectionResetError):
                            if scenario not in ("timeout", "oversized"):
                                raise
                if process.wait(timeout=3):
                    raise RuntimeError(f"{scenario}: client exited with {process.returncode}")
            finally:
                if process.poll() is None:
                    process.kill()
    path.unlink()


def run_suite(client, mock, path):
    run(client, "missing", path)
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as stale:
        stale.bind(str(path))
    run(client, "missing", path)
    path.unlink()
    print("missing and stale socket")

    with subprocess.Popen([mock, path], stdout=subprocess.PIPE) as server:
        try:
            ready, _, _ = select.select([server.stdout], [], [], 3)
            if not ready or server.stdout.readline() != b"ready\n":
                raise RuntimeError("mock bridge did not start")
            run(client, "round-trip", path)
            print("round-trip with addin codec, epoch guard, edits and 512-note batch")
        finally:
            server.terminate()
            server.wait(timeout=3)
    path.unlink()

    for scenario in ("timeout", "bad-read-count", "bad-note", "truncated", "bad-hello",
                     "oversized", "nul", "bad-write-count", "short-write-count",
                     "unsupported", "unready", "fragmented"):
        run_scripted(client, scenario, path)
        print(scenario)


if __name__ == "__main__":
    mock = Path(sys.argv[1]).resolve()
    for client in sys.argv[2:]:
        print(f"\n{client}", flush=True)
        with tempfile.TemporaryDirectory(prefix="clipbridge-sdk-", dir="/tmp") as directory:
            run_suite(Path(client).resolve(), mock, Path(directory) / "mock.sock")
