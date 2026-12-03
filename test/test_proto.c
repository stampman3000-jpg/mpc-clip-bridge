/* SPDX-License-Identifier: MIT
 * Host unit tests for /run/mpc-ext.sock protocol parser and formatter.
 */
#include "../src/proto.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_parse_commands(void) {
    CbRequest req;
    uint32_t expect = 99;
    char err[128] = {0};

    assert(cb_parse_header("HELLO", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_HELLO && expect == 0);

    assert(cb_parse_header("TRACKS", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_TRACKS && expect == 0);

    assert(cb_parse_header("LIST", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_LIST && expect == 0);

    assert(cb_parse_header("READ 2 1", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_READ && req.col == 2 && req.row == 1);

    assert(cb_parse_header("WRITE 1 0 36 480 110 240 100 if_epoch=7", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_WRITE_BATCH && req.col == 1 && req.row == 0 && req.if_epoch == 7 && req.batch_count == 1);
    assert(req.batch[0].note == 36 && req.batch[0].tick == 480 && req.batch[0].vel == 110 &&
           req.batch[0].length == 240 && req.batch[0].prob == 100);

    assert(cb_parse_header("WRITE_BATCH 0 1 22", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_WRITE_BATCH && req.col == 0 && req.row == 1 && expect == 22);

    CbNote note;
    assert(cb_parse_note_line("42 960 88 240 75", &note, err, sizeof(err)) == 1);
    assert(note.note == 42 && note.tick == 960 && note.vel == 88 && note.length == 240 && note.prob == 75);

    assert(cb_parse_header("REPLACE 1 0 36 960 961 1 if_epoch=2", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_REPLACE && req.col == 1 && req.row == 0 && req.note_filter == 36 &&
           req.tick_start == 960 && req.tick_end == 961 && req.if_epoch == 2 && expect == 1);

    assert(cb_parse_header("DELETE 1 0 -1 0 3840", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_DELETE && req.note_filter == -1 && req.tick_start == 0 && req.tick_end == 3840);

    assert(cb_parse_header("CLEAR 0 0", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_CLEAR && req.col == 0 && req.row == 0);

    assert(cb_parse_header("SET_LEN 2 0 1920 if_epoch=5", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_SET_LEN && req.col == 2 && req.row == 0 &&
           req.tick_end == 1920 && req.if_epoch == 5 && expect == 0);
    assert(cb_parse_header("SET_LEN 2 0 60", &req, &expect, err, sizeof(err)) == 0);

    assert(cb_parse_header("POS", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_POS && req.pos_single == 0 && expect == 0);
    assert(cb_parse_header("POS 3", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_POS && req.pos_single == 1 && req.col == 3 && expect == 0);
    assert(cb_parse_header("POS 0", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_POS && req.pos_single == 1 && req.col == 0);

    assert(cb_parse_header("SCENES", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_SCENES && expect == 0);

    assert(cb_parse_header("LAUNCH 2", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_LAUNCH && req.row == 2 && req.launch_has_col == 0 && req.if_epoch == 0);
    assert(cb_parse_header("LAUNCH 2 if_epoch=9", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_LAUNCH && req.row == 2 && req.launch_has_col == 0 && req.if_epoch == 9);
    assert(cb_parse_header("LAUNCH 1 3", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_LAUNCH && req.row == 1 && req.col == 3 && req.launch_has_col == 1 && req.if_epoch == 0);
    assert(cb_parse_header("LAUNCH 1 3 if_epoch=4", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_LAUNCH && req.row == 1 && req.col == 3 && req.launch_has_col == 1 && req.if_epoch == 4);

    assert(cb_parse_header("STOP 0", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_STOP && req.col == 0 && req.if_epoch == 0);
    assert(cb_parse_header("STOP 5 if_epoch=11", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_STOP && req.col == 5 && req.if_epoch == 11);

    assert(cb_parse_header("STOP_ALL", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_STOP_ALL && req.if_epoch == 0);
    assert(cb_parse_header("STOP_ALL if_epoch=6", &req, &expect, err, sizeof(err)) == 1);
    assert(req.kind == CB_CMD_STOP_ALL && req.if_epoch == 6);

    /* Reject invalid inputs */
    assert(cb_parse_header("SCENES 1", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("LAUNCH", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("LAUNCH -1", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("LAUNCH 128", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("LAUNCH 1 -1", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("LAUNCH 1 128", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("LAUNCH 1 2 3", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("LAUNCH 1 2 if_epoch=abc", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("LAUNCH 1 2 if_epoch=3 extra", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("STOP", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("STOP -1", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("STOP 128", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("STOP 0 1", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("STOP_ALL 0", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("STOP_ALL if_epoch=bad", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("POS 128", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("POS -1", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("POS abc", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("POS 0 1", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("READ 999 0", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("WRITE 0 0 128 0 100 240", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("WRITE_BATCH 0 0 0", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("DELETE 0 0 36 480 480", &req, &expect, err, sizeof(err)) == 0);
    assert(cb_parse_header("NOPE", &req, &expect, err, sizeof(err)) == 0);
}

static void test_format_responses(void) {
    char buf[1024];
    CbRequest req = { .kind = CB_CMD_HELLO };
    CbResponse resp = { .ok = 1, .ready = 1, .epoch = 3, .rev = 12, .cols = 8, .rows = 4, .sel_col = 0, .sel_row = 1, .seq_mode = 0 };
    size_t n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strstr(buf, "OK proto=2 fw=3.10.1.12 caps=native_clips_rw,tracks,epoch,set_len epoch=3 rev=12 ready=1 cols=8 rows=4 sel_col=0 sel_row=1 seq_mode=0\n") != NULL);

    resp.has_pos = 1;
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strstr(buf, "OK proto=2 fw=3.10.1.12 caps=native_clips_rw,tracks,epoch,set_len,pos epoch=3 rev=12 ready=1 cols=8 rows=4 sel_col=0 sel_row=1 seq_mode=0\n") != NULL);

    resp.has_meta = 1;
    resp.has_launch = 1;
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strstr(buf, "OK proto=2 fw=3.10.1.12 caps=native_clips_rw,tracks,epoch,set_len,pos,meta,launch epoch=3 rev=12 ready=1 cols=8 rows=4 sel_col=0 sel_row=1 seq_mode=0\n") != NULL);

    req.kind = CB_CMD_SET_LEN;
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    resp.length_ticks = 3840;
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf, "OK len=3840\n") == 0);

    req.kind = CB_CMD_TRACKS;
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    resp.track_count = 1;
    resp.tracks[0].col = 0;
    snprintf(resp.tracks[0].type, sizeof(resp.tracks[0].type), "plugin");
    snprintf(resp.tracks[0].name, sizeof(resp.tracks[0].name), "Plugin 001");
    snprintf(resp.tracks[0].plugin, sizeof(resp.tracks[0].plugin), "TrackBoy");
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strstr(buf, "TRACK col=0 type=plugin name=\"Plugin 001\" plugin=\"TrackBoy\"\n") != NULL);
    assert(strstr(buf, "END count=1\n") != NULL);

    resp.has_meta = 1;
    resp.tracks[0].color = 0x00a8ffu;
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strcmp(buf, "TRACK col=0 type=plugin name=\"Plugin 001\" plugin=\"TrackBoy\" color=00a8ff\nEND count=1\n") == 0);

    req.kind = CB_CMD_SCENES;
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    resp.has_meta = 1;
    resp.scene_count = 2;
    resp.scenes[0] = (CbSceneInfo){ .row = 0, .color = 0x000000u, .name = "Main" };
    resp.scenes[1] = (CbSceneInfo){ .row = 1, .color = 0xff6600u, .name = "Intro" };
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf,
        "SCENE row=0 name=\"Main\" color=000000\n"
        "SCENE row=1 name=\"Intro\" color=ff6600\n"
        "END count=2\n") == 0);

    req.kind = CB_CMD_LAUNCH;
    req.row = 2;
    req.launch_has_col = 0;
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf, "OK row=2\n") == 0);

    req.row = 1;
    req.col = 3;
    req.launch_has_col = 1;
    cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf, "OK row=1 col=3\n") == 0);

    req.kind = CB_CMD_STOP;
    req.col = 3;
    cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf, "OK col=3\n") == 0);

    req.kind = CB_CMD_STOP_ALL;
    cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf, "OK\n") == 0);

    req.kind = CB_CMD_LIST;
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    resp.clip_count = 3;
    resp.clips[0] = (CbClipInfo){ .col = 0, .row = 0, .extent = 61440 };
    resp.clips[1] = (CbClipInfo){ .col = 1, .row = 0, .extent = 61440, .track_loop_ticks = 61440 };
    resp.clips[2] = (CbClipInfo){ .col = 1, .row = 1, .extent = 3840 };
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strcmp(buf, "CLIP col=0 row=0 state=0 notes=0 len=61440 sel=0 loop_len=0\n"
                       "CLIP col=1 row=0 state=0 notes=0 len=61440 sel=0 loop_len=61440\n"
                       "CLIP col=1 row=1 state=0 notes=0 len=3840 sel=0\n"
                       "END count=3\n") == 0);

    req.kind = CB_CMD_READ;
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    resp.note_count = 2;
    resp.notes[0] = (CbNote){ .tick = 0, .length = 240, .note = 36, .vel = 127, .prob = 100 };
    resp.notes[1] = (CbNote){ .tick = 240, .length = 240, .note = 42, .vel = 64, .prob = 90 };
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strstr(buf, "NOTE tick=0 note=36 vel=127 len=240 prob=100\n") != NULL);
    assert(strstr(buf, "NOTE tick=240 note=42 vel=64 len=240 prob=90\n") != NULL);
    assert(strstr(buf, "END count=2\n") != NULL);

    /* POS single-track (Main row=0 with loop_len) */
    req.kind = CB_CMD_POS;
    req.pos_single = 1;
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    resp.playing = 1;
    resp.bpm = 120.0;
    resp.seq_tick = 720;
    resp.seq_len = 3840;
    resp.ts_us = 184920312ULL;
    resp.epoch = 3;
    resp.pos_count = 1;
    resp.pos_clips[0] = (CbClipPos){
        .col = 0, .row = 0, .state = 4, .tick = 720, .len = 3840, .track_loop_ticks = 0
    };
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strcmp(buf,
        "OK col=0 row=0 state=4 tick=720 len=3840 loop_len=0 playing=1 seq_tick=720 seq_len=3840 bpm=120.00 ts_us=184920312 epoch=3\n") == 0);

    /* POS single-track (Clip Matrix row>0 omits loop_len) */
    resp.pos_clips[0] = (CbClipPos){
        .col = 1, .row = 2, .state = 4, .tick = 240, .len = 1920
    };
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf,
        "OK col=1 row=2 state=4 tick=240 len=1920 playing=1 seq_tick=720 seq_len=3840 bpm=120.00 ts_us=184920312 epoch=3\n") == 0);

    /* POS batched (all active tracks + transport) */
    req.pos_single = 0;
    resp.rec = 0;
    resp.ts_num = 4;
    resp.ts_den = 4;
    resp.pos_count = 2;
    resp.pos_clips[0] = (CbClipPos){
        .col = 0, .row = 0, .state = 4, .tick = 720, .len = 3840, .track_loop_ticks = 0
    };
    resp.pos_clips[1] = (CbClipPos){
        .col = 1, .row = 2, .state = 4, .tick = 240, .len = 1920
    };
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf,
        "TRANSPORT playing=1 rec=0 bpm=120.00 ts_num=4 ts_den=4 seq_tick=720 seq_len=3840 ts_us=184920312 epoch=3\n"
        "CLIP col=0 row=0 state=4 tick=720 len=3840 loop_len=0\n"
        "CLIP col=1 row=2 state=4 tick=240 len=1920\n"
        "END count=2\n") == 0);

    /* FOCUS */
    {
        uint32_t expect = 99;
        char err[64] = {0};
        assert(cb_parse_header("FOCUS extra", &req, &expect, err, sizeof(err)) == 0);
        assert(cb_parse_header("FOCUS", &req, &expect, err, sizeof(err)) == 1);
        assert(req.kind == CB_CMD_FOCUS && expect == 0);
    }
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    resp.focus_mode = 0x2084u;
    resp.focus_modal = 0;
    resp.focus_col = 2;
    snprintf(resp.focus_track, sizeof(resp.focus_track), "Track 3");
    snprintf(resp.focus_plugin, sizeof(resp.focus_plugin), "TrackBoy");
    resp.epoch = 5;
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0);
    assert(strcmp(buf,
        "OK mode=0x2084 modal=0 col=2 track=\"Track 3\" plugin=\"TrackBoy\" epoch=5\n") == 0);

    /* PLAY_TOGGLE */
    {
        uint32_t expect = 99;
        char err[64] = {0};
        assert(cb_parse_header("PLAY_TOGGLE extra", &req, &expect, err, sizeof(err)) == 0);
        assert(cb_parse_header("PLAY_TOGGLE", &req, &expect, err, sizeof(err)) == 1);
        assert(req.kind == CB_CMD_PLAY_TOGGLE && expect == 0);
    }
    memset(&resp, 0, sizeof(resp));
    resp.ok = 1;
    resp.playing = 1;
    n = cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(n > 0 && strcmp(buf, "OK playing=1\n") == 0);

    resp.ok = 0;
    snprintf(resp.err, sizeof(resp.err), "no_clip_at_slot");
    cb_format_response(&req, &resp, "3.10.1.12", buf, sizeof(buf));
    assert(strcmp(buf, "ERR no_clip_at_slot\n") == 0);
}

int main(void) {
    test_parse_commands();
    test_format_responses();
    printf("test_proto: ALL PASSED\n");
    return 0;
}
