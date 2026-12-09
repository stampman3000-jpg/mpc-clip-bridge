/* SPDX-License-Identifier: MIT */
#include "engine.h"
#include "../../sdk/clipbridge.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>

enum {
    IDLE, QUEUED, WRITING, WRITTEN, NEEDS_BRIDGE, NEEDS_PROJECT,
    PROJECT_CHANGED, NEEDS_V2, CHECK_GRID, FAILED
};

typedef struct {
    pthread_t worker;
    atomic_int status;
    atomic_int stopping;
} HelloClip;

static int write_clip(const HelloClip *instance) {
    /* Track 1, first Clip Matrix row. Four sixteenths starting at tick 0. */
    static const clipbridge_note phrase[] = {
        {  0, 120, 60, 100, 100},
        {240, 120, 64, 100, 100},
        {480, 120, 67, 100, 100},
        {720, 120, 72, 100, 100}
    };
    clipbridge_client client;
    clipbridge_info info;
    uint32_t written = 0;
    clipbridge_init(&client);
    const char *path = getenv("MPC_EXT_SOCK");
    clipbridge_result result = clipbridge_connect(&client, path && *path ? path : NULL, 3000);
    if (result == CLIPBRIDGE_OK && !atomic_load(&instance->stopping)) {
        result = clipbridge_hello(&client, &info);
        if (result == CLIPBRIDGE_OK) {
            if (!info.ready) {
                result = CLIPBRIDGE_NOT_READY;
            } else if (!clipbridge_has_capability(&info, "native_clips_rw")) {
                result = CLIPBRIDGE_UNSUPPORTED_PROTOCOL;
            } else if (!atomic_load(&instance->stopping)) {
                result = clipbridge_write(&client, 0, 1, phrase, sizeof(phrase) / sizeof(phrase[0]),
                                          info.epoch, &written);
            }
        }
    }
    clipbridge_close(&client);

    switch (result) {
        case CLIPBRIDGE_OK: return written == 4 ? WRITTEN : CHECK_GRID;
        case CLIPBRIDGE_NOT_PRESENT: return NEEDS_BRIDGE;
        case CLIPBRIDGE_NOT_READY: return NEEDS_PROJECT;
        case CLIPBRIDGE_EPOCH_MISMATCH: return PROJECT_CHANGED;
        case CLIPBRIDGE_UNSUPPORTED_PROTOCOL: return NEEDS_V2;
        case CLIPBRIDGE_TIMEOUT:
        case CLIPBRIDGE_IO_ERROR:
        case CLIPBRIDGE_BAD_REPLY: return CHECK_GRID;
        default:
            fprintf(stderr, "Hello Clip: %s\n", clipbridge_error(&client));
            return FAILED;
    }
}

static void *worker_main(void *data) {
    HelloClip *instance = data;
    const struct timespec pause = {0, 20000000L};
    while (!atomic_load(&instance->stopping)) {
        if (atomic_load(&instance->status) == QUEUED) {
            atomic_store(&instance->status, WRITING);
            atomic_store(&instance->status, write_clip(instance));
        } else {
            nanosleep(&pause, NULL);
        }
    }
    return NULL;
}

static void *create(const char *data_dir) {
    (void)data_dir;
    HelloClip *instance = malloc(sizeof(*instance));
    if (!instance) return NULL;
    atomic_init(&instance->status, IDLE);
    atomic_init(&instance->stopping, 0);
    if (pthread_create(&instance->worker, NULL, worker_main, instance) != 0) {
        free(instance);
        return NULL;
    }
    return instance;
}

static void destroy(void *data) {
    HelloClip *instance = data;
    atomic_store(&instance->stopping, 1);
    pthread_join(instance->worker, NULL);
    free(instance);
}

/* The status readout occupies parameter 0 so the wrapper cannot coalesce a tap. */
static void set_param(void *data, const char *key, const char *value) {
    HelloClip *instance = data;
    if (strcmp(key, "write_clip") || atof(value) <= 0.5) return;
    int status = atomic_load(&instance->status);
    if (status != QUEUED && status != WRITING)
        atomic_compare_exchange_strong(&instance->status, &status, QUEUED);
}

static int get_param(void *data, const char *key, char *text, int capacity) {
    if (strcmp(key, "status")) return 0;
    static const char *const messages[] = {
        "Ready", "Queued", "Writing clip", "Wrote 4 notes",
        "Install Clip Bridge", "Open an MPC project", "Project changed",
        "Needs protocol v2", "Check the Clip Matrix", "Write failed"
    };
    HelloClip *instance = data;
    snprintf(text, (size_t)capacity, "%s", messages[atomic_load(&instance->status)]);
    return 1;
}

static void process(void *data, const int16_t *input, int16_t *output, int frames) {
    (void)data;
    memmove(output, input, (size_t)frames * 2 * sizeof(*output));
}

const mpc_engine_t *mpc_engine(void) {
    static const mpc_engine_t engine = {
        .create = create,
        .destroy = destroy,
        .set_param = set_param,
        .get_param = get_param,
        .process = process
    };
    return &engine;
}
