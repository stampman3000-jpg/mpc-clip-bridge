/* SPDX-License-Identifier: MIT
 * mpc-clip-ctl: CLI test client for /run/mpc-ext.sock (v2).
 *
 * Usage:
 *   mpc-clip-ctl hello
 *   mpc-clip-ctl tracks
 *   mpc-clip-ctl scenes
 *   mpc-clip-ctl list
 *   mpc-clip-ctl pos [col]
 *   mpc-clip-ctl launch <row> [col] [if_epoch=<u32>]
 *   mpc-clip-ctl stop <col> [if_epoch=<u32>]
 *   mpc-clip-ctl stop-all [if_epoch=<u32>]
 *   mpc-clip-ctl read <col> <row>
 *   mpc-clip-ctl write <col> <row> <note> <tick> <vel> <len> [prob]
 *   mpc-clip-ctl write-notes <track> <json> [row=<u>] [if_epoch=<u32>]
 *   mpc-clip-ctl write-notes <json> [row=<u>] [if_epoch=<u32>]
 *   mpc-clip-ctl delete <col> <row> <note|-1> <tick_start> <tick_end>
 *   mpc-clip-ctl clear <col> <row>
 *   mpc-clip-ctl set-len <col> <row> <len_ticks>
 *   mpc-clip-ctl demo-2track [row]   # write drums to col 0 + bass to col 1, then read both
 */
#include "proto.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define WN_MAX_NOTES 2048u
#define WN_BATCH     CB_MAX_BATCH_NOTES
#define WN_DEFAULT_TICKS_PER_STEP 240
#define WN_SET_LEN_MIN 120
#define WN_SET_LEN_MAX 983040

static int connect_sock(const char *path) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { perror("socket"); return -1; }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("connect /run/mpc-ext.sock");
        close(fd);
        return -1;
    }
    return fd;
}

/* Send payload, print the reply. If first_line is non-NULL, copy the first
 * response line (including newline if present) into it. multiline_resp
 * keeps reading until END or ERR. Returns 0 on OK, 1 on error. */
static int send_cmd_ex(int fd, const char *payload, int multiline_resp,
                       char *first_line, size_t first_cap) {
    size_t len = strlen(payload);
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = write(fd, payload + sent, len - sent);
        if (n <= 0) { perror("write"); return 1; }
        sent += (size_t)n;
    }

    char line[512];
    int got_first = 0;
    for (;;) {
        size_t i = 0;
        while (i + 1 < sizeof(line)) {
            char c = 0;
            ssize_t r = read(fd, &c, 1);
            if (r <= 0) return (i == 0) ? 1 : 0;
            line[i++] = c;
            if (c == '\n') break;
        }
        line[i] = '\0';
        fputs(line, stdout);
        if (!got_first && first_line && first_cap) {
            snprintf(first_line, first_cap, "%s", line);
            got_first = 1;
        }
        if (strncmp(line, "ERR ", 4) == 0) return 1;
        if (!multiline_resp) return 0;
        if (strncmp(line, "END", 3) == 0) return 0;
    }
}

static int send_cmd(int fd, const char *payload, int multiline_resp) {
    return send_cmd_ex(fd, payload, multiline_resp, NULL, 0);
}

static int run_demo_2track(int fd, unsigned row) {
    /* Track 0 (Drums): 16-step beat (kick 1/5/9/13, snare 5/13, hats every step) */
    static const uint8_t kicks[16]  = { 127,0,0,0, 110,0,0,0, 122,0,0,0, 106,0,0,0 };
    static const uint8_t snares[16] = { 0,0,0,0, 116,0,0,0, 0,0,0,0, 127,0,0,0 };
    static const uint8_t hats[16]   = { 104,52,86,48, 100,56,84,62, 104,52,86,48, 100,56,92,70 };

    char buf[4096];
    int pos = snprintf(buf, sizeof(buf), "WRITE_BATCH 0 %u 22\n", row);
    for (int s = 0; s < 16; s++) {
        int tick = s * 240;
        if (kicks[s])  pos += snprintf(buf + pos, sizeof(buf) - (size_t)pos, "36 %d %u 240 100\n", tick, kicks[s]);
        if (snares[s]) pos += snprintf(buf + pos, sizeof(buf) - (size_t)pos, "38 %d %u 240 100\n", tick, snares[s]);
        pos += snprintf(buf + pos, sizeof(buf) - (size_t)pos, "42 %d %u 240 100\n", tick, hats[s]);
    }
    printf("--- Writing 22-note drum pattern to col=0 row=%u ---\n", row);
    if (send_cmd(fd, buf, 0) != 0) return 1;

    /* Track 1 (Bass/Synth): 8-note C-minor tracker bassline */
    static const struct { int step; int note; int vel; int len; } bass[8] = {
        {  0, 36, 120, 480 }, {  3, 36,  92, 240 },
        {  4, 39, 108, 240 }, {  6, 43, 115, 480 },
        {  8, 36, 122, 480 }, { 11, 41,  98, 240 },
        { 12, 43, 118, 480 }, { 14, 46, 105, 480 }
    };
    pos = snprintf(buf, sizeof(buf), "WRITE_BATCH 1 %u 8\n", row);
    for (int i = 0; i < 8; i++) {
        pos += snprintf(buf + pos, sizeof(buf) - (size_t)pos, "%d %d %d %d 100\n",
                        bass[i].note, bass[i].step * 240, bass[i].vel, bass[i].len);
    }
    printf("--- Writing 8-note bassline to col=1 row=%u ---\n", row);
    if (send_cmd(fd, buf, 0) != 0) return 1;

    printf("--- Reading back col=0 row=%u ---\n", row);
    snprintf(buf, sizeof(buf), "READ 0 %u\n", row);
    if (send_cmd(fd, buf, 1) != 0) return 1;

    printf("--- Reading back col=1 row=%u ---\n", row);
    snprintf(buf, sizeof(buf), "READ 1 %u\n", row);
    return send_cmd(fd, buf, 1);
}

/* ---------- write-notes: tiny JSON reader for the Korobeiniki schema ---------- */

typedef struct {
    int64_t step;
    int64_t note;
    int64_t velocity;
    int64_t length_steps;
} WnNote;

typedef struct {
    int has_track;
    int track;          /* 1-based UI track */
    int has_col;
    int col;            /* 0-based wire col */
    int has_row;
    unsigned row;
    int has_ticks;
    int64_t ticks_per_step;
    int has_len;
    int64_t clip_len_ticks;
    uint32_t nnotes;
    WnNote notes[WN_MAX_NOTES];
} WnTrack;

typedef struct {
    const char *p;
    const char *end;
    char err[160];
} WnParser;

typedef struct {
    int has_row;
    unsigned row;
    int has_ticks;
    int64_t ticks_per_step;
    int has_len;
    int64_t clip_len_ticks;
    uint32_t ntracks;
    WnTrack tracks[8];
} WnDoc;

static void wn_err(WnParser *ps, const char *msg) {
    if (!ps->err[0]) snprintf(ps->err, sizeof ps->err, "%s", msg);
}

static void wn_skip_ws(WnParser *ps) {
    while (ps->p < ps->end && isspace((unsigned char)*ps->p)) ps->p++;
}

static int wn_peek(WnParser *ps) {
    wn_skip_ws(ps);
    return (ps->p < ps->end) ? (unsigned char)*ps->p : 0;
}

static int wn_eat(WnParser *ps, char c) {
    if (wn_peek(ps) != c) {
        snprintf(ps->err, sizeof ps->err, "expected '%c'", c);
        return 0;
    }
    ps->p++;
    return 1;
}

static int wn_skip_string(WnParser *ps) {
    if (!wn_eat(ps, '"')) return 0;
    while (ps->p < ps->end) {
        char c = *ps->p++;
        if (c == '"') return 1;
        if (c == '\\') {
            if (ps->p >= ps->end) break;
            ps->p++;
        }
        if (c == '\n') break;
    }
    wn_err(ps, "unterminated string");
    return 0;
}

static int wn_parse_string_into(WnParser *ps, char *out, size_t cap) {
    if (!wn_eat(ps, '"')) return 0;
    size_t n = 0;
    while (ps->p < ps->end) {
        char c = *ps->p++;
        if (c == '"') {
            if (out && cap) out[n < cap ? n : cap - 1] = '\0';
            return 1;
        }
        if (c == '\\') {
            if (ps->p >= ps->end) break;
            c = *ps->p++;
            switch (c) {
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            default: break;
            }
        }
        if (out && n + 1 < cap) out[n++] = c;
    }
    wn_err(ps, "unterminated string");
    return 0;
}

static int wn_parse_number(WnParser *ps, int64_t *out) {
    wn_skip_ws(ps);
    char *end = NULL;
    if (ps->p >= ps->end) { wn_err(ps, "expected number"); return 0; }
    errno = 0;
    long long v = strtoll(ps->p, &end, 10);
    if (end == ps->p || errno) { wn_err(ps, "bad number"); return 0; }
    /* tolerate a fractional part we don't use (e.g. tempo_bpm) */
    ps->p = end;
    if (ps->p < ps->end && *ps->p == '.') {
        ps->p++;
        while (ps->p < ps->end && isdigit((unsigned char)*ps->p)) ps->p++;
    }
    if (ps->p < ps->end && (*ps->p == 'e' || *ps->p == 'E')) {
        ps->p++;
        if (ps->p < ps->end && (*ps->p == '+' || *ps->p == '-')) ps->p++;
        while (ps->p < ps->end && isdigit((unsigned char)*ps->p)) ps->p++;
    }
    *out = (int64_t)v;
    return 1;
}

static int wn_skip_value(WnParser *ps);

static int wn_skip_object_or_array(WnParser *ps, char open_c, char close_c) {
    if (!wn_eat(ps, open_c)) return 0;
    if (wn_peek(ps) == close_c) { ps->p++; return 1; }
    for (;;) {
        if (open_c == '{') {
            if (!wn_skip_string(ps)) return 0;
            if (!wn_eat(ps, ':')) return 0;
        }
        if (!wn_skip_value(ps)) return 0;
        int c = wn_peek(ps);
        if (c == ',') { ps->p++; continue; }
        if (c == close_c) { ps->p++; return 1; }
        wn_err(ps, "expected ',' or closing bracket");
        return 0;
    }
}

static int wn_skip_value(WnParser *ps) {
    int c = wn_peek(ps);
    if (c == '"') return wn_skip_string(ps);
    if (c == '{') return wn_skip_object_or_array(ps, '{', '}');
    if (c == '[') return wn_skip_object_or_array(ps, '[', ']');
    if (c == 't' || c == 'f' || c == 'n') {
        while (ps->p < ps->end && isalpha((unsigned char)*ps->p)) ps->p++;
        return 1;
    }
    if (c == '-' || c == '+' || isdigit(c)) {
        int64_t dummy;
        return wn_parse_number(ps, &dummy);
    }
    wn_err(ps, "expected value");
    return 0;
}

static int wn_parse_note_object(WnParser *ps, WnNote *n) {
    memset(n, 0, sizeof *n);
    int got_step = 0, got_note = 0, got_vel = 0, got_len = 0;
    n->velocity = 100;
    n->length_steps = 1;
    if (!wn_eat(ps, '{')) return 0;
    if (wn_peek(ps) == '}') { ps->p++; wn_err(ps, "empty note object"); return 0; }
    for (;;) {
        char key[32];
        if (!wn_parse_string_into(ps, key, sizeof key)) return 0;
        if (!wn_eat(ps, ':')) return 0;
        int64_t v = 0;
        if (!strcmp(key, "step") || !strcmp(key, "note") ||
            !strcmp(key, "velocity") || !strcmp(key, "vel") ||
            !strcmp(key, "length_steps") || !strcmp(key, "len")) {
            if (!wn_parse_number(ps, &v)) return 0;
            if (!strcmp(key, "step")) { n->step = v; got_step = 1; }
            else if (!strcmp(key, "note")) { n->note = v; got_note = 1; }
            else if (!strcmp(key, "velocity") || !strcmp(key, "vel")) {
                n->velocity = v; got_vel = 1;
            } else { n->length_steps = v; got_len = 1; }
            (void)got_vel; (void)got_len;
        } else {
            if (!wn_skip_value(ps)) return 0;
        }
        int c = wn_peek(ps);
        if (c == ',') { ps->p++; continue; }
        if (c == '}') { ps->p++; break; }
        wn_err(ps, "expected ',' or '}' in note");
        return 0;
    }
    if (!got_step || !got_note) { wn_err(ps, "note missing step or note"); return 0; }
    return 1;
}

static int wn_parse_notes_array(WnParser *ps, WnTrack *t) {
    if (!wn_eat(ps, '[')) return 0;
    t->nnotes = 0;
    if (wn_peek(ps) == ']') { ps->p++; return 1; }
    for (;;) {
        if (t->nnotes >= WN_MAX_NOTES) { wn_err(ps, "too many notes (max 2048)"); return 0; }
        if (!wn_parse_note_object(ps, &t->notes[t->nnotes])) return 0;
        t->nnotes++;
        int c = wn_peek(ps);
        if (c == ',') { ps->p++; continue; }
        if (c == ']') { ps->p++; return 1; }
        wn_err(ps, "expected ',' or ']' in notes");
        return 0;
    }
}

static int wn_parse_track_object(WnParser *ps, WnTrack *t) {
    memset(t, 0, sizeof *t);
    if (!wn_eat(ps, '{')) return 0;
    if (wn_peek(ps) == '}') { ps->p++; return 1; }
    for (;;) {
        char key[40];
        if (!wn_parse_string_into(ps, key, sizeof key)) return 0;
        if (!wn_eat(ps, ':')) return 0;
        if (!strcmp(key, "track")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            t->has_track = 1; t->track = (int)v;
        } else if (!strcmp(key, "col")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            t->has_col = 1; t->col = (int)v;
        } else if (!strcmp(key, "row")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            if (v < 0) { wn_err(ps, "row out of range"); return 0; }
            t->has_row = 1; t->row = (unsigned)v;
        } else if (!strcmp(key, "ticks_per_step")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            t->has_ticks = 1; t->ticks_per_step = v;
        } else if (!strcmp(key, "clip_len_ticks")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            t->has_len = 1; t->clip_len_ticks = v;
        } else if (!strcmp(key, "notes")) {
            if (!wn_parse_notes_array(ps, t)) return 0;
        } else {
            if (!wn_skip_value(ps)) return 0;
        }
        int c = wn_peek(ps);
        if (c == ',') { ps->p++; continue; }
        if (c == '}') { ps->p++; return 1; }
        wn_err(ps, "expected ',' or '}' in track");
        return 0;
    }
}

static int wn_parse_tracks_array(WnParser *ps, WnDoc *doc) {
    if (!wn_eat(ps, '[')) return 0;
    doc->ntracks = 0;
    if (wn_peek(ps) == ']') { ps->p++; return 1; }
    for (;;) {
        if (doc->ntracks >= 8) { wn_err(ps, "too many tracks (max 8)"); return 0; }
        if (!wn_parse_track_object(ps, &doc->tracks[doc->ntracks])) return 0;
        doc->ntracks++;
        int c = wn_peek(ps);
        if (c == ',') { ps->p++; continue; }
        if (c == ']') { ps->p++; return 1; }
        wn_err(ps, "expected ',' or ']' in tracks");
        return 0;
    }
}

static int wn_parse_doc(WnParser *ps, WnDoc *doc) {
    memset(doc, 0, sizeof *doc);
    int got_top_track = 0;
    WnTrack top;
    memset(&top, 0, sizeof top);
    if (!wn_eat(ps, '{')) return 0;
    if (wn_peek(ps) == '}') { ps->p++; wn_err(ps, "empty JSON object"); return 0; }
    for (;;) {
        char key[40];
        if (!wn_parse_string_into(ps, key, sizeof key)) return 0;
        if (!wn_eat(ps, ':')) return 0;
        if (!strcmp(key, "tracks")) {
            if (!wn_parse_tracks_array(ps, doc)) return 0;
        } else if (!strcmp(key, "notes")) {
            if (!wn_parse_notes_array(ps, &top)) return 0;
            got_top_track = 1;
        } else if (!strcmp(key, "track")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            top.has_track = 1; top.track = (int)v; got_top_track = 1;
        } else if (!strcmp(key, "col")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            top.has_col = 1; top.col = (int)v; got_top_track = 1;
        } else if (!strcmp(key, "row")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            if (v < 0) { wn_err(ps, "row out of range"); return 0; }
            doc->has_row = 1; doc->row = (unsigned)v;
            top.has_row = 1; top.row = (unsigned)v;
        } else if (!strcmp(key, "ticks_per_step")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            doc->has_ticks = 1; doc->ticks_per_step = v;
        } else if (!strcmp(key, "clip_len_ticks")) {
            int64_t v; if (!wn_parse_number(ps, &v)) return 0;
            doc->has_len = 1; doc->clip_len_ticks = v;
        } else {
            if (!wn_skip_value(ps)) return 0;
        }
        int c = wn_peek(ps);
        if (c == ',') { ps->p++; continue; }
        if (c == '}') { ps->p++; break; }
        wn_err(ps, "expected ',' or '}' in document");
        return 0;
    }
    wn_skip_ws(ps);
    if (doc->ntracks == 0 && got_top_track) {
        if (doc->has_ticks && !top.has_ticks) {
            top.has_ticks = 1; top.ticks_per_step = doc->ticks_per_step;
        }
        if (doc->has_len && !top.has_len) {
            top.has_len = 1; top.clip_len_ticks = doc->clip_len_ticks;
        }
        doc->tracks[0] = top;
        doc->ntracks = 1;
    }
    if (doc->ntracks == 0) { wn_err(ps, "JSON has no tracks or notes"); return 0; }
    /* inherit document-level defaults */
    for (uint32_t i = 0; i < doc->ntracks; i++) {
        WnTrack *t = &doc->tracks[i];
        if (!t->has_ticks && doc->has_ticks) {
            t->has_ticks = 1; t->ticks_per_step = doc->ticks_per_step;
        }
        if (!t->has_len && doc->has_len) {
            t->has_len = 1; t->clip_len_ticks = doc->clip_len_ticks;
        }
        if (!t->has_row && doc->has_row) {
            t->has_row = 1; t->row = doc->row;
        }
    }
    return 1;
}

static int wn_load_file(const char *path, WnDoc *doc, char *err, size_t err_cap) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, err_cap, "cannot open %s: %s", path, strerror(errno));
        return 0;
    }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); snprintf(err, err_cap, "seek failed"); return 0; }
    long sz = ftell(f);
    if (sz < 2 || sz > 8 * 1024 * 1024) {
        fclose(f);
        snprintf(err, err_cap, "JSON file size looks wrong (%ld)", sz);
        return 0;
    }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); snprintf(err, err_cap, "seek failed"); return 0; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); snprintf(err, err_cap, "out of memory"); return 0; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf); fclose(f);
        snprintf(err, err_cap, "short read of %s", path);
        return 0;
    }
    fclose(f);
    buf[sz] = '\0';
    WnParser ps;
    memset(&ps, 0, sizeof ps);
    ps.p = buf;
    ps.end = buf + sz;
    int ok = wn_parse_doc(&ps, doc);
    if (!ok) snprintf(err, err_cap, "JSON parse error: %s", ps.err[0] ? ps.err : "unknown");
    free(buf);
    return ok;
}

static int parse_u32_kv_line(const char *line, const char *key, uint32_t *out) {
    char pat[64];
    snprintf(pat, sizeof pat, "%s=", key);
    const char *p = strstr(line, pat);
    if (!p) return 0;
    p += strlen(pat);
    char *end = NULL;
    unsigned long v = strtoul(p, &end, 10);
    if (end == p) return 0;
    *out = (uint32_t)v;
    return 1;
}

static int wn_resolve_track(WnTrack *t, unsigned cli_row, int cli_row_set, char *err, size_t err_cap) {
    if (t->has_track && (t->track < 1 || t->track > 128)) {
        snprintf(err, err_cap, "track %d out of range (want 1..128)", t->track);
        return 0;
    }
    if (t->has_col && (t->col < 0 || t->col >= 128)) {
        snprintf(err, err_cap, "col %d out of range", t->col);
        return 0;
    }
    if (t->has_track && t->has_col && t->col != t->track - 1) {
        snprintf(err, err_cap, "track %d and col %d disagree (col should be track-1)",
                 t->track, t->col);
        return 0;
    }
    if (!t->has_col) {
        if (!t->has_track) {
            snprintf(err, err_cap, "track object has neither track nor col");
            return 0;
        }
        t->col = t->track - 1;
        t->has_col = 1;
    }
    if (!t->has_track) {
        t->track = t->col + 1;
        t->has_track = 1;
    }
    if (cli_row_set) {
        t->row = cli_row;
        t->has_row = 1;
    } else if (!t->has_row) {
        t->row = 0;
        t->has_row = 1;
    }
    if (!t->has_ticks || t->ticks_per_step <= 0)
        t->ticks_per_step = WN_DEFAULT_TICKS_PER_STEP;
    if (!t->has_len) {
        int64_t max_end = 0;
        for (uint32_t i = 0; i < t->nnotes; i++) {
            int64_t end = (t->notes[i].step + t->notes[i].length_steps) * t->ticks_per_step;
            if (end > max_end) max_end = end;
        }
        t->clip_len_ticks = max_end > 0 ? max_end : 3840;
        t->has_len = 1;
    }
    if (t->clip_len_ticks < WN_SET_LEN_MIN || t->clip_len_ticks > WN_SET_LEN_MAX) {
        snprintf(err, err_cap, "clip_len_ticks %" PRId64 " out of range (%d..%d)",
                 t->clip_len_ticks, WN_SET_LEN_MIN, WN_SET_LEN_MAX);
        return 0;
    }
    for (uint32_t i = 0; i < t->nnotes; i++) {
        const WnNote *n = &t->notes[i];
        if (n->note < 0 || n->note > 127) {
            snprintf(err, err_cap, "note %" PRId64 " out of range", n->note);
            return 0;
        }
        if (n->velocity < 1 || n->velocity > 127) {
            snprintf(err, err_cap, "velocity %" PRId64 " out of range", n->velocity);
            return 0;
        }
        if (n->length_steps < 1) {
            snprintf(err, err_cap, "length_steps %" PRId64 " must be >= 1", n->length_steps);
            return 0;
        }
        if (n->step < 0) {
            snprintf(err, err_cap, "step %" PRId64 " must be >= 0", n->step);
            return 0;
        }
        int64_t start = n->step * t->ticks_per_step;
        int64_t leng = n->length_steps * t->ticks_per_step;
        if (leng < 1) {
            snprintf(err, err_cap, "note length in ticks is 0");
            return 0;
        }
        if (start + leng > t->clip_len_ticks) {
            snprintf(err, err_cap,
                     "note at step %" PRId64 " overruns clip_len_ticks %" PRId64,
                     n->step, t->clip_len_ticks);
            return 0;
        }
    }
    return 1;
}

static int wn_write_one(int fd, const WnTrack *t, uint32_t epoch, int epoch_guard) {
    char hdr[192], resp[256];

    if (epoch_guard)
        snprintf(hdr, sizeof hdr, "SET_LEN %d %u %" PRId64 " if_epoch=%u\n",
                 t->col, t->row, t->clip_len_ticks, epoch);
    else
        snprintf(hdr, sizeof hdr, "SET_LEN %d %u %" PRId64 "\n",
                 t->col, t->row, t->clip_len_ticks);
    printf("--- SET_LEN track=%d col=%d row=%u len=%" PRId64 " ---\n",
           t->track, t->col, t->row, t->clip_len_ticks);
    if (send_cmd_ex(fd, hdr, 0, resp, sizeof resp) != 0) {
        fprintf(stderr, "write-notes: SET_LEN failed for track %d (col %d): %s",
                t->track, t->col, resp[0] ? resp : "(no reply)\n");
        return 1;
    }

    uint32_t total = t->nnotes;
    uint32_t off = 0;
    do {
        uint32_t chunk = total - off;
        if (chunk > WN_BATCH) chunk = (uint32_t)WN_BATCH;
        /* First chunk deletes [0, len); later chunks append with empty [0, 0). */
        int64_t t0 = 0;
        int64_t t1 = (off == 0) ? t->clip_len_ticks : 0;
        size_t cap = 192 + (size_t)chunk * 80 + 4;
        char *payload = (char *)malloc(cap);
        if (!payload) { fprintf(stderr, "write-notes: out of memory\n"); return 1; }
        int n;
        if (epoch_guard)
            n = snprintf(payload, cap, "REPLACE %d %u -1 %" PRId64 " %" PRId64 " %u if_epoch=%u\n",
                         t->col, t->row, t0, t1, chunk, epoch);
        else
            n = snprintf(payload, cap, "REPLACE %d %u -1 %" PRId64 " %" PRId64 " %u\n",
                         t->col, t->row, t0, t1, chunk);
        for (uint32_t i = 0; i < chunk && n > 0 && (size_t)n < cap; i++) {
            const WnNote *note = &t->notes[off + i];
            int64_t tick = note->step * t->ticks_per_step;
            int64_t leng = note->length_steps * t->ticks_per_step;
            int w = snprintf(payload + n, cap - (size_t)n, "%" PRId64 " %" PRId64 " %" PRId64 " %" PRId64 " 100\n",
                             note->note, tick, note->velocity, leng);
            if (w < 0) { free(payload); return 1; }
            n += w;
        }
        printf("--- REPLACE track=%d col=%d row=%u notes=%u..%u of %u t0=%" PRId64 " t1=%" PRId64 " ---\n",
               t->track, t->col, t->row, off, off + chunk, total, t0, t1);
        resp[0] = '\0';
        int rc = send_cmd_ex(fd, payload, 0, resp, sizeof resp);
        free(payload);
        if (rc != 0) {
            fprintf(stderr, "write-notes: REPLACE failed for track %d (col %d): %s",
                    t->track, t->col, resp[0] ? resp : "(no reply)\n");
            if (strstr(resp, "no_clip_at_slot")) {
                fprintf(stderr,
                        "write-notes: Main clip missing on track %d (col %d, row %u). "
                        "Create a clip on that track and retry. Stopping.\n",
                        t->track, t->col, t->row);
            }
            return 1;
        }
        off += chunk;
    } while (off < total);
    return 0;
}

static int run_write_notes(int fd, int argc, char **argv) {
    /* argv[1] is "write-notes". Remaining: [<track>] <json> [row=<u>] [if_epoch=<u32>] */
    int want_track = 0; /* 0 = all */
    const char *path = NULL;
    unsigned cli_row = 0;
    int cli_row_set = 0;
    int epoch_set = 0;
    uint32_t cli_epoch = 0;

    for (int i = 2; i < argc; i++) {
        if (!strncmp(argv[i], "row=", 4)) {
            char *end = NULL;
            unsigned long v = strtoul(argv[i] + 4, &end, 10);
            if (!end || *end || v > 127) {
                fprintf(stderr, "write-notes: bad row=\n");
                return 2;
            }
            cli_row = (unsigned)v;
            cli_row_set = 1;
            continue;
        }
        if (!strncmp(argv[i], "if_epoch=", 9)) {
            char *end = NULL;
            unsigned long v = strtoul(argv[i] + 9, &end, 10);
            if (!end || *end) {
                fprintf(stderr, "write-notes: bad if_epoch=\n");
                return 2;
            }
            cli_epoch = (uint32_t)v;
            epoch_set = 1;
            continue;
        }
        if (!path && want_track == 0 && argv[i][0] >= '1' && argv[i][0] <= '9' &&
            !strchr(argv[i], '.') && !strchr(argv[i], '/')) {
            /* bare integer: 1-based track filter. Paths like "2.json" are files. */
            char *end = NULL;
            long v = strtol(argv[i], &end, 10);
            if (end && *end == '\0' && v >= 1 && v <= 128) {
                want_track = (int)v;
                continue;
            }
        }
        if (!path) { path = argv[i]; continue; }
        fprintf(stderr, "write-notes: unexpected argument '%s'\n", argv[i]);
        return 2;
    }
    if (!path) {
        fprintf(stderr,
            "Usage: mpc-clip-ctl write-notes <track> <json> [row=<u>] [if_epoch=<u32>]\n"
            "       mpc-clip-ctl write-notes <json> [row=<u>] [if_epoch=<u32>]\n");
        return 2;
    }

    WnDoc doc;
    char err[192];
    if (!wn_load_file(path, &doc, err, sizeof err)) {
        fprintf(stderr, "write-notes: %s\n", err);
        return 1;
    }

    /* Filter / attach CLI track number. */
    if (want_track) {
        uint32_t kept = 0;
        for (uint32_t i = 0; i < doc.ntracks; i++) {
            WnTrack *t = &doc.tracks[i];
            int matches = 0;
            if (t->has_track && t->track == want_track) matches = 1;
            if (t->has_col && t->col == want_track - 1) matches = 1;
            if (matches) {
                if (kept != i) doc.tracks[kept] = *t;
                kept++;
            }
        }
        if (kept == 0 && doc.ntracks == 1 &&
            !doc.tracks[0].has_track && !doc.tracks[0].has_col) {
            /* single bare notes list: apply the CLI track number */
            doc.tracks[0].has_track = 1;
            doc.tracks[0].track = want_track;
            kept = 1;
        }
        if (kept == 0) {
            fprintf(stderr, "write-notes: no track %d in %s\n", want_track, path);
            return 1;
        }
        doc.ntracks = kept;
    }

    for (uint32_t i = 0; i < doc.ntracks; i++) {
        if (!wn_resolve_track(&doc.tracks[i], cli_row, cli_row_set, err, sizeof err)) {
            fprintf(stderr, "write-notes: %s\n", err);
            return 1;
        }
    }

    char hello_line[512];
    hello_line[0] = '\0';
    printf("--- HELLO ---\n");
    if (send_cmd_ex(fd, "HELLO\n", 0, hello_line, sizeof hello_line) != 0) {
        fprintf(stderr, "write-notes: HELLO failed\n");
        return 1;
    }
    uint32_t ready = 0, cols = 0, epoch = 0;
    parse_u32_kv_line(hello_line, "ready", &ready);
    parse_u32_kv_line(hello_line, "cols", &cols);
    parse_u32_kv_line(hello_line, "epoch", &epoch);
    if (!ready) {
        fprintf(stderr, "write-notes: bridge not ready (HELLO ready=0)\n");
        return 1;
    }
    int epoch_guard = 1;
    if (epoch_set) {
        if (cli_epoch == 0) epoch_guard = 0;
        else epoch = cli_epoch;
    }
    for (uint32_t i = 0; i < doc.ntracks; i++) {
        unsigned need = (unsigned)doc.tracks[i].col + 1u;
        if (cols < need) {
            fprintf(stderr, "write-notes: project has %u columns, track %d needs col %d\n",
                    cols, doc.tracks[i].track, doc.tracks[i].col);
            return 1;
        }
    }

    for (uint32_t i = 0; i < doc.ntracks; i++) {
        if (wn_write_one(fd, &doc.tracks[i], epoch, epoch_guard) != 0)
            return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr,
            "Usage: mpc-clip-ctl <hello|tracks|scenes|list|pos|launch|stop|stop-all|read|write|write-notes|delete|clear|set-len|demo-2track> [args...]\n");
        return 2;
    }
    const char *sock = getenv("MPC_EXT_SOCK");
    if (!sock || !sock[0]) sock = MPC_EXT_SOCK_PATH;

    int fd = connect_sock(sock);
    if (fd < 0) return 1;

    char cmd[512];
    int rc = 0;
    if (strcmp(argv[1], "hello") == 0) {
        rc = send_cmd(fd, "HELLO\n", 0);
    } else if (strcmp(argv[1], "tracks") == 0) {
        rc = send_cmd(fd, "TRACKS\n", 1);
    } else if (strcmp(argv[1], "scenes") == 0 && argc == 2) {
        rc = send_cmd(fd, "SCENES\n", 1);
    } else if (strcmp(argv[1], "list") == 0) {
        rc = send_cmd(fd, "LIST\n", 1);
    } else if (strcmp(argv[1], "pos") == 0 && argc == 2) {
        rc = send_cmd(fd, "POS\n", 1);
    } else if (strcmp(argv[1], "pos") == 0 && argc == 3) {
        snprintf(cmd, sizeof(cmd), "POS %s\n", argv[2]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "launch") == 0 && argc == 3) {
        snprintf(cmd, sizeof(cmd), "LAUNCH %s\n", argv[2]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "launch") == 0 && argc == 4) {
        snprintf(cmd, sizeof(cmd), "LAUNCH %s %s\n", argv[2], argv[3]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "launch") == 0 && argc == 5) {
        snprintf(cmd, sizeof(cmd), "LAUNCH %s %s %s\n", argv[2], argv[3], argv[4]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "stop") == 0 && argc == 3) {
        snprintf(cmd, sizeof(cmd), "STOP %s\n", argv[2]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "stop") == 0 && argc == 4) {
        snprintf(cmd, sizeof(cmd), "STOP %s %s\n", argv[2], argv[3]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "stop-all") == 0 && argc == 2) {
        rc = send_cmd(fd, "STOP_ALL\n", 0);
    } else if (strcmp(argv[1], "stop-all") == 0 && argc == 3) {
        snprintf(cmd, sizeof(cmd), "STOP_ALL %s\n", argv[2]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "read") == 0 && argc == 4) {
        snprintf(cmd, sizeof(cmd), "READ %s %s\n", argv[2], argv[3]);
        rc = send_cmd(fd, cmd, 1);
    } else if (strcmp(argv[1], "write") == 0 && (argc == 8 || argc == 9)) {
        snprintf(cmd, sizeof(cmd), "WRITE %s %s %s %s %s %s %s\n",
                 argv[2], argv[3], argv[4], argv[5], argv[6], argv[7],
                 argc == 9 ? argv[8] : "100");
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "write-notes") == 0) {
        rc = run_write_notes(fd, argc, argv);
    } else if (strcmp(argv[1], "delete") == 0 && argc == 7) {
        snprintf(cmd, sizeof(cmd), "DELETE %s %s %s %s %s\n",
                 argv[2], argv[3], argv[4], argv[5], argv[6]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "clear") == 0 && argc == 4) {
        snprintf(cmd, sizeof(cmd), "CLEAR %s %s\n", argv[2], argv[3]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "set-len") == 0 && argc == 5) {
        snprintf(cmd, sizeof(cmd), "SET_LEN %s %s %s\n", argv[2], argv[3], argv[4]);
        rc = send_cmd(fd, cmd, 0);
    } else if (strcmp(argv[1], "focus") == 0 && argc == 2) {
        rc = send_cmd(fd, "FOCUS\n", 0);
    } else if (strcmp(argv[1], "play-toggle") == 0 && argc == 2) {
        rc = send_cmd(fd, "PLAY_TOGGLE\n", 0);
    } else if (strcmp(argv[1], "demo-2track") == 0) {
        unsigned row = (argc >= 3) ? (unsigned)strtoul(argv[2], NULL, 10) : 0u;
        rc = run_demo_2track(fd, row);
    } else {
        fprintf(stderr, "Bad arguments for '%s'\n", argv[1]);
        rc = 2;
    }

    close(fd);
    return rc;
}
