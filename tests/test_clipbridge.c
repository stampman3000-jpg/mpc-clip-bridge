/* SPDX-License-Identifier: MIT */
#include "../sdk/clipbridge.h"

#include <assert.h>
#include <stdlib.h>

static void expect(clipbridge_client *client, clipbridge_result actual, clipbridge_result expected) {
    if (actual != expected) {
        fprintf(stderr, "Expected result %d, got %d (%s)\n", expected, actual, clipbridge_error(client));
        abort();
    }
}

static void round_trip(clipbridge_client *client) {
    clipbridge_info info;
    expect(client, clipbridge_hello(client, &info), CLIPBRIDGE_OK);
    assert(info.protocol == 2 && info.ready && info.epoch == 7 && info.revision == 12);
    assert(info.columns == 2 && info.rows == 2 && info.selected_column == 0 && info.selected_row == 1);
    assert(!info.sequence_mode && strcmp(info.firmware, "3.10.1.12") == 0);
    assert(clipbridge_has_capability(&info, "native_clips_rw"));
    assert(clipbridge_has_capability(&info, "set_len"));
    assert(!clipbridge_has_capability(&info, "native_clips"));

    clipbridge_note notes[CLIPBRIDGE_MAX_BATCH_NOTES];
    size_t count;
    expect(client, clipbridge_read(client, 0, 1, notes, 4, &count), CLIPBRIDGE_NO_CLIP);
    assert(strcmp(clipbridge_error(client), "no_clip_at_slot") == 0);

    int64_t length;
    expect(client, clipbridge_set_length(client, 0, 1, 3840, info.epoch, &length), CLIPBRIDGE_OK);
    assert(length == 3840 && !*clipbridge_error(client));
    expect(client, clipbridge_read(client, 0, 1, notes, 4, &count), CLIPBRIDGE_OK);
    assert(count == 0);

    clipbridge_note phrase[] = {
        {0,   480, 36, 110, 100},
        {240, 120, 38, 100,  75},
        {480, 120, 42, 127,   0},
        {720, 120, 48,   1, 100}
    };
    uint32_t written;
    phrase[2].velocity = 0;
    expect(client, clipbridge_write(client, 0, 1, phrase, 4, info.epoch, &written),
           CLIPBRIDGE_INVALID_ARGUMENT);
    phrase[2].velocity = 127;
    expect(client, clipbridge_write(client, 0, 1, phrase, 4, info.epoch - 1, &written),
           CLIPBRIDGE_EPOCH_MISMATCH);
    assert(strcmp(clipbridge_error(client), "epoch_mismatch") == 0);
    expect(client, clipbridge_write(client, 0, 1, phrase, 4, info.epoch, &written), CLIPBRIDGE_OK);
    assert(written == 4);

    expect(client, clipbridge_read(client, 0, 1, notes, 2, &count), CLIPBRIDGE_BUFFER_TOO_SMALL);
    assert(count == 4 && notes[1].note == 38);
    expect(client, clipbridge_read(client, 0, 1, notes, 4, &count), CLIPBRIDGE_OK);
    assert(count == 4);
    for (size_t i = 0; i < count; ++i) {
        assert(notes[i].tick == phrase[i].tick && notes[i].length == phrase[i].length);
        assert(notes[i].note == phrase[i].note && notes[i].velocity == phrase[i].velocity);
        assert(notes[i].probability == phrase[i].probability);
    }

    const clipbridge_note replacement = {300, 60, 40, 85, 50};
    uint32_t removed;
    expect(client, clipbridge_replace(client, 0, 1, -1, 240, 480, &replacement, 1,
                                      info.epoch, &removed, &written), CLIPBRIDGE_OK);
    assert(removed == 1 && written == 1);
    expect(client, clipbridge_read(client, 0, 1, notes, 4, &count), CLIPBRIDGE_OK);
    assert(count == 4 && notes[0].note == 36 && notes[1].note == 40 && notes[2].tick == 480);
    expect(client, clipbridge_delete(client, 0, 1, 40, 300, 301, info.epoch, &removed), CLIPBRIDGE_OK);
    assert(removed == 1);
    expect(client, clipbridge_clear(client, 0, 1, info.epoch, &removed), CLIPBRIDGE_OK);
    assert(removed == 3);

    const size_t batch = CLIPBRIDGE_MAX_BATCH_NOTES;
    for (size_t i = 0; i < batch; ++i) {
        notes[i].tick = (int64_t)i * 2;
        notes[i].length = 1;
        notes[i].note = (int)(i % 128);
        notes[i].velocity = 100;
        notes[i].probability = 100;
    }
    expect(client, clipbridge_write(client, 0, 1, notes, batch, info.epoch, &written), CLIPBRIDGE_OK);
    assert(written == batch);
    expect(client, clipbridge_read(client, 0, 1, NULL, 0, &count), CLIPBRIDGE_BUFFER_TOO_SMALL);
    assert(count == batch);
    expect(client, clipbridge_read(client, 0, 1, notes, batch, &count), CLIPBRIDGE_OK);
    assert(count == batch && notes[batch - 1].tick == (int64_t)(batch - 1) * 2);
    expect(client, clipbridge_replace(client, 0, 1, -1, 0, 3840, NULL, 0,
                                      info.epoch, &removed, &written), CLIPBRIDGE_OK);
    assert(removed == batch && written == 0);
    expect(client, clipbridge_read(client, 0, 1, NULL, 0, &count), CLIPBRIDGE_OK);
    assert(count == 0);
}

static void scripted_reply(clipbridge_client *client, const char *scenario) {
    clipbridge_info info;
    if (strcmp(scenario, "unsupported") == 0) {
        expect(client, clipbridge_hello(client, &info), CLIPBRIDGE_UNSUPPORTED_PROTOCOL);
        expect(client, clipbridge_hello(client, &info), CLIPBRIDGE_NOT_CONNECTED);
        return;
    }
    if (strcmp(scenario, "unready") == 0) {
        expect(client, clipbridge_hello(client, &info), CLIPBRIDGE_OK);
        assert(!info.ready && !info.epoch && info.selected_row == -1);
        size_t count;
        expect(client, clipbridge_read(client, 0, 1, NULL, 0, &count), CLIPBRIDGE_NOT_READY);
        assert(count == 0 && strcmp(clipbridge_error(client), "mpc_not_ready") == 0);
        return;
    }
    if (strcmp(scenario, "fragmented") == 0) {
        expect(client, clipbridge_hello(client, &info), CLIPBRIDGE_OK);
        assert(info.epoch == UINT32_MAX && info.selected_row == 0);
        assert(clipbridge_has_capability(&info, "future_cap"));
        clipbridge_note note;
        size_t count;
        expect(client, clipbridge_read(client, 0, 0, &note, 1, &count), CLIPBRIDGE_OK);
        assert(count == 1 && note.tick == INT64_MAX && note.probability == 100);
        return;
    }
    if (strcmp(scenario, "bad-hello") == 0 || strcmp(scenario, "oversized") == 0 ||
        strcmp(scenario, "nul") == 0) {
        expect(client, clipbridge_hello(client, &info), CLIPBRIDGE_BAD_REPLY);
        expect(client, clipbridge_hello(client, &info), CLIPBRIDGE_NOT_CONNECTED);
        return;
    }
    if (strcmp(scenario, "bad-write-count") == 0 || strcmp(scenario, "short-write-count") == 0) {
        clipbridge_note note = {0, 120, 60, 100, 100};
        uint32_t written = UINT32_MAX;
        clipbridge_result result = clipbridge_write(client, 0, 1, &note, 1, 7, &written);
        if (strcmp(scenario, "short-write-count") == 0) {
            expect(client, result, CLIPBRIDGE_OK);
            assert(written == 0);
        } else {
            expect(client, result, CLIPBRIDGE_BAD_REPLY);
            assert(written == UINT32_MAX);
        }
        return;
    }

    clipbridge_note note;
    size_t count = 1;
    clipbridge_result expected = strcmp(scenario, "timeout") == 0 ? CLIPBRIDGE_TIMEOUT : CLIPBRIDGE_BAD_REPLY;
    expect(client, clipbridge_read(client, 0, 1, &note, 1, &count), expected);
    assert(count == 0);
    expect(client, clipbridge_read(client, 0, 1, &note, 1, &count), CLIPBRIDGE_NOT_CONNECTED);
}

int main(int argc, char **argv) {
    assert(argc == 3);
    const char *scenario = argv[1], *path = argv[2];
    clipbridge_client client;
    clipbridge_init(&client);
    if (strcmp(scenario, "missing") == 0) {
        expect(&client, clipbridge_connect(&client, path, 1000), CLIPBRIDGE_NOT_PRESENT);
        assert(*clipbridge_error(&client));
    } else {
        int timeout = strcmp(scenario, "timeout") == 0 ? 160 : 2000;
        expect(&client, clipbridge_connect(&client, path, timeout), CLIPBRIDGE_OK);
        if (strcmp(scenario, "round-trip") == 0) round_trip(&client);
        else scripted_reply(&client, scenario);
    }
    clipbridge_close(&client);
    clipbridge_close(&client);
    return 0;
}
