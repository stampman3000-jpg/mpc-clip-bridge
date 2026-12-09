/* SPDX-License-Identifier: MIT
 * Local note-clip fixture. Use the addin's own parser and response formatter.
 */
#include "../src/proto.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

typedef struct {
    int present;
    int64_t length;
    uint32_t count;
    CbNote notes[CB_MAX_READ_NOTES];
} MockClip;

static MockClip clips[2][2] = {{{1, 3840, 0, {{0}}}}};

static int compare_notes(const void *left, const void *right) {
    const CbNote *a = left, *b = right;
    if (a->tick < b->tick) return -1;
    if (a->tick > b->tick) return 1;
    return (int)a->note - (int)b->note;
}

static void handle(const CbRequest *req, CbResponse *resp) {
    const uint32_t epoch = 7;
    if (req->kind == CB_CMD_HELLO) {
        resp->epoch = epoch;
        resp->rev = 12;
        resp->cols = 2;
        resp->rows = 2;
        resp->ready = 1;
        resp->sel_row = 1;
        resp->ok = 1;
        return;
    }
    if (req->if_epoch && req->if_epoch != epoch) {
        strcpy(resp->err, "epoch_mismatch");
        return;
    }
    if (req->col >= 2 || req->row >= 2) {
        strcpy(resp->err, "clip_out_of_range");
        return;
    }
    MockClip *clip = &clips[req->col][req->row];
    if (req->kind == CB_CMD_SET_LEN || (req->row > 0 && req->batch_count))
        clip->present = 1;
    if (!clip->present) {
        strcpy(resp->err, "no_clip_at_slot");
        return;
    }
    resp->ok = 1;
    switch (req->kind) {
        case CB_CMD_SET_LEN:
            resp->length_ticks = clip->length = req->tick_end;
            return;
        case CB_CMD_READ:
            resp->note_count = clip->count;
            memcpy(resp->notes, clip->notes, clip->count * sizeof(CbNote));
            return;
        case CB_CMD_REPLACE:
        case CB_CMD_DELETE:
        case CB_CMD_CLEAR: {
            int64_t first_tick = req->tick_start;
            int64_t end_tick = req->kind == CB_CMD_CLEAR ? INT64_MAX : req->tick_end;
            int pitch = req->kind == CB_CMD_CLEAR ? -1 : req->note_filter;
            uint32_t keep = 0;
            for (uint32_t i = 0; i < clip->count; ++i) {
                CbNote note = clip->notes[i];
                if (note.tick < first_tick || note.tick >= end_tick ||
                    (pitch >= 0 && note.note != pitch)) {
                    clip->notes[keep++] = note;
                }
            }
            resp->removed = clip->count - keep;
            clip->count = keep;
            if (req->kind != CB_CMD_REPLACE) {
                resp->affected = resp->removed;
                return;
            }
            break;
        }
        case CB_CMD_WRITE_BATCH:
            break;
        default:
            resp->ok = 0;
            strcpy(resp->err, "unsupported_cmd");
            return;
    }

    uint32_t room = CB_MAX_READ_NOTES - clip->count;
    resp->affected = req->batch_count < room ? req->batch_count : room;
    memcpy(clip->notes + clip->count, req->batch, resp->affected * sizeof(CbNote));
    clip->count += resp->affected;
    qsort(clip->notes, clip->count, sizeof(CbNote), compare_notes);
}

static int write_response(int fd, const char *buf, size_t bytes) {
    while (bytes) {
        ssize_t written = write(fd, buf, bytes);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return 0;
        buf += written;
        bytes -= (size_t)written;
    }
    return 1;
}

static void serve_client(int fd) {
    FILE *input = fdopen(fd, "r");
    if (!input) {
        close(fd);
        return;
    }
    char line[512];
    static char reply[131072];
    while (fgets(line, sizeof(line), input)) {
        CbRequest req;
        CbResponse resp;
        memset(&resp, 0, sizeof(resp));
        uint32_t expected = 0;
        if (cb_parse_header(line, &req, &expected, resp.err, sizeof(resp.err))) {
            for (uint32_t i = 0; i < expected; ++i) {
                if (!fgets(line, sizeof(line), input)) goto done;
                if (!resp.err[0] &&
                    cb_parse_note_line(line, &req.batch[req.batch_count], resp.err, sizeof(resp.err)))
                    ++req.batch_count;
            }
            if (!resp.err[0]) handle(&req, &resp);
        }
        size_t bytes = cb_format_response(&req, &resp, "3.10.1.12", reply, sizeof(reply));
        if (!write_response(fd, reply, bytes)) break;
    }
done:
    fclose(input);
}

int main(int argc, char **argv) {
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
#ifdef __APPLE__
    addr.sun_len = sizeof(addr);
#endif
    if (argc != 2 || strlen(argv[1]) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "Usage: mock-bridge /tmp/socket-path\n");
        return 2;
    }
    strcpy(addr.sun_path, argv[1]);
    signal(SIGPIPE, SIG_IGN);
    int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener < 0 || bind(listener, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(listener, 4) != 0) {
        perror("Start mock bridge");
        return 1;
    }
    puts("ready");
    fflush(stdout);
    for (;;) {
        int fd = accept(listener, NULL, NULL);
        if (fd < 0 && errno == EINTR) continue;
        if (fd < 0) {
            perror("Accept client");
            break;
        }
        serve_client(fd);
    }
    close(listener);
    unlink(addr.sun_path);
    return 1;
}
