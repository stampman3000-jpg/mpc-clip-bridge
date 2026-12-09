/* SPDX-License-Identifier: MIT */
#ifndef CLIPBRIDGE_H_INCLUDED
#define CLIPBRIDGE_H_INCLUDED

/*
 * Clip Bridge SDK 1.0.0. Include in C99 or C++ on Linux or macOS.
 * For strict C99 builds, enable POSIX.1-2008 headers with -D_POSIX_C_SOURCE=200809L.
 * Run all client operations on a worker. Each connection has a single owner
 * and supports one outstanding request. Initialize before use and do not copy.
 */
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define CLIPBRIDGE_SDK_VERSION "1.0.0"
#define CLIPBRIDGE_PROTOCOL_VERSION 2u
#define CLIPBRIDGE_SOCKET_PATH "/run/mpc-ext.sock"
#define CLIPBRIDGE_PPQ 960
#define CLIPBRIDGE_MAX_BATCH_NOTES 512u
#define CLIPBRIDGE_MAX_READ_NOTES 2048u
#define CLIPBRIDGE_MIN_LENGTH 120
#define CLIPBRIDGE_MAX_LENGTH 983040

typedef enum {
    CLIPBRIDGE_OK = 0,
    CLIPBRIDGE_NOT_PRESENT,
    CLIPBRIDGE_NOT_READY,
    CLIPBRIDGE_UNSUPPORTED_PROTOCOL,
    CLIPBRIDGE_EPOCH_MISMATCH,
    CLIPBRIDGE_NO_CLIP,
    CLIPBRIDGE_TIMEOUT,
    CLIPBRIDGE_IO_ERROR,
    CLIPBRIDGE_BAD_REPLY,
    CLIPBRIDGE_SERVER_ERROR,
    CLIPBRIDGE_BUFFER_TOO_SMALL,
    CLIPBRIDGE_INVALID_ARGUMENT,
    CLIPBRIDGE_NOT_CONNECTED
} clipbridge_result;

typedef struct {
    int64_t tick;        /* From clip start, at CLIPBRIDGE_PPQ */
    int64_t length;      /* Ticks, at least 1 */
    int note;            /* MIDI pitch, 0..127 */
    int velocity;        /* 1..127 */
    int probability;     /* Percent, 0..100. Use 100 for an unconditional note. */
} clipbridge_note;

typedef struct {
    uint32_t protocol;
    uint32_t epoch;
    uint32_t revision;
    uint32_t columns;
    uint32_t rows;
    int selected_column;
    int selected_row;
    int ready;
    int sequence_mode;
    char firmware[32];
    char capabilities[256];   /* Comma-separated, including extensions this SDK does not know */
} clipbridge_info;

/* Storage belongs to the caller. The members are private to the implementation. */
typedef struct {
    int fd;
    int timeout_ms;
    size_t input_offset;
    size_t input_size;
    char input[4096];
    char error[1024];
} clipbridge_client;

static inline void clipbridge_init(clipbridge_client *client) {
    memset(client, 0, sizeof(*client));
    client->fd = -1;
}

/* Idempotent. The last diagnostic remains available after closing. */
static inline void clipbridge_close(clipbridge_client *client) {
    if (client->fd >= 0) close(client->fd);
    client->fd = -1;
    client->input_offset = 0;
    client->input_size = 0;
}

/* The last diagnostic lives until the next operation. Server ERR text is verbatim. */
static inline const char *clipbridge_error(const clipbridge_client *client) {
    return client->error;
}

static inline clipbridge_result clipbridge_detail_fail(clipbridge_client *client,
                                                       clipbridge_result result,
                                                       const char *message) {
    if (result == CLIPBRIDGE_IO_ERROR || result == CLIPBRIDGE_TIMEOUT ||
        result == CLIPBRIDGE_BAD_REPLY || result == CLIPBRIDGE_NOT_PRESENT ||
        result == CLIPBRIDGE_UNSUPPORTED_PROTOCOL) {
        clipbridge_close(client);
    }
    snprintf(client->error, sizeof(client->error), "%s", message);
    return result;
}

static inline clipbridge_result clipbridge_detail_io_error(clipbridge_client *client,
                                                           const char *operation, int error) {
    clipbridge_close(client);
    snprintf(client->error, sizeof(client->error), "%s (errno %d)", operation, error);
    return CLIPBRIDGE_IO_ERROR;
}

static inline int64_t clipbridge_detail_now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return -1;
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static inline clipbridge_result clipbridge_detail_deadline(clipbridge_client *client,
                                                           int64_t *deadline) {
    int64_t now = clipbridge_detail_now_ms();
    if (now < 0) return clipbridge_detail_io_error(client, "Read monotonic clock", errno);
    *deadline = now + client->timeout_ms;
    return CLIPBRIDGE_OK;
}

/* A single budget covers the entire command and reply, including partial I/O. */
static inline clipbridge_result clipbridge_detail_wait(clipbridge_client *client, short events,
                                                       int64_t deadline) {
    for (;;) {
        int64_t now = clipbridge_detail_now_ms();
        if (now < 0) return clipbridge_detail_io_error(client, "Read monotonic clock", errno);
        if (now >= deadline)
            return clipbridge_detail_fail(client, CLIPBRIDGE_TIMEOUT, "Clip Bridge timed out");
        int remaining = (int)(deadline - now);
        struct pollfd poll_fd = {client->fd, events, 0};
        /* Linux AF_UNIX returns EAGAIN when the listen backlog is full. Wait
         * briefly and retry connect in that case rather than polling the fd. */
        int ready = events ? poll(&poll_fd, 1, remaining)
                           : poll(NULL, 0, remaining < 10 ? remaining : 10);
        if (ready > 0 || (!events && ready == 0)) return CLIPBRIDGE_OK;
        if (ready < 0 && errno != EINTR)
            return clipbridge_detail_io_error(client, "Poll Clip Bridge socket", errno);
    }
}

/* NULL path uses CLIPBRIDGE_SOCKET_PATH. Timeout must be positive and also
 * applies separately to each subsequent command. Call clipbridge_hello next. */
static inline clipbridge_result clipbridge_connect(clipbridge_client *client,
                                                    const char *path, int timeout_ms) {
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
#ifdef __APPLE__
    addr.sun_len = sizeof(addr);
#endif
    if (!path) path = CLIPBRIDGE_SOCKET_PATH;
    size_t length = strlen(path);
    clipbridge_close(client);
    client->error[0] = '\0';
    if (!length || length >= sizeof(addr.sun_path) || timeout_ms <= 0)
        return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT,
                                      "Invalid socket path or timeout");

    memcpy(addr.sun_path, path, length + 1);
    client->timeout_ms = timeout_ms;
    int64_t deadline = 0;
    clipbridge_result result = clipbridge_detail_deadline(client, &deadline);
    if (result != CLIPBRIDGE_OK) return result;

    client->fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (client->fd < 0)
        return clipbridge_detail_io_error(client, "Open Clip Bridge socket", errno);
    if (fcntl(client->fd, F_SETFD, FD_CLOEXEC) < 0 ||
        fcntl(client->fd, F_SETFL, O_NONBLOCK) < 0)
        return clipbridge_detail_io_error(client, "Configure Clip Bridge socket", errno);
#if !defined(MSG_NOSIGNAL) && defined(SO_NOSIGPIPE)
    const int enabled = 1;
    if (setsockopt(client->fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) < 0)
        return clipbridge_detail_io_error(client, "Set SO_NOSIGPIPE", errno);
#endif
    for (;;) {
        if (connect(client->fd, (struct sockaddr *)&addr, sizeof(addr)) == 0)
            return CLIPBRIDGE_OK;
        int error = errno;
        if (error == EAGAIN || error == EWOULDBLOCK) {
            result = clipbridge_detail_wait(client, 0, deadline);
            if (result != CLIPBRIDGE_OK) return result;
            continue;
        }
        if (error == EINPROGRESS || error == EINTR) {
            result = clipbridge_detail_wait(client, POLLOUT, deadline);
            if (result != CLIPBRIDGE_OK) return result;
            socklen_t size = sizeof(error);
            if (getsockopt(client->fd, SOL_SOCKET, SO_ERROR, &error, &size) < 0)
                return clipbridge_detail_io_error(client, "Check Clip Bridge connection", errno);
            if (error == 0) return CLIPBRIDGE_OK;
        }
        if (error == ENOENT || error == ECONNREFUSED)
            return clipbridge_detail_fail(client, CLIPBRIDGE_NOT_PRESENT,
                                          "Clip Bridge socket has no listener");
        return clipbridge_detail_io_error(client, "Connect to Clip Bridge", error);
    }
}

static inline int clipbridge_detail_retry_io(void) {
    return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK;
}

static inline clipbridge_result clipbridge_detail_send(clipbridge_client *client,
                                                       const char *data, int64_t *deadline) {
    client->error[0] = '\0';
    if (client->fd < 0)
        return clipbridge_detail_fail(client, CLIPBRIDGE_NOT_CONNECTED, "Connect to Clip Bridge first");
    clipbridge_result result = clipbridge_detail_deadline(client, deadline);
    if (result != CLIPBRIDGE_OK) return result;
#if defined(MSG_NOSIGNAL)
    const int flags = MSG_NOSIGNAL;
#elif defined(SO_NOSIGPIPE)
    const int flags = 0;
#else
#error "Clip Bridge needs MSG_NOSIGNAL or SO_NOSIGPIPE"
#endif
    size_t length = strlen(data);
    while (length) {
        result = clipbridge_detail_wait(client, POLLOUT, *deadline);
        if (result != CLIPBRIDGE_OK) return result;
        ssize_t sent = send(client->fd, data, length, flags);
        if (sent < 0 && clipbridge_detail_retry_io()) continue;
        if (sent <= 0)
            return clipbridge_detail_io_error(client, "Send Clip Bridge request", sent < 0 ? errno : EPIPE);
        data += sent;
        length -= (size_t)sent;
    }
    return CLIPBRIDGE_OK;
}

#define CLIPBRIDGE_DETAIL_LINE_SIZE 1024u

static inline clipbridge_result clipbridge_detail_receive(clipbridge_client *client,
                                                          char *line, int64_t deadline) {
    size_t used = 0;
    for (;;) {
        if (client->input_offset == client->input_size) {
            clipbridge_result result = clipbridge_detail_wait(client, POLLIN, deadline);
            if (result != CLIPBRIDGE_OK) return result;
            ssize_t got = recv(client->fd, client->input, sizeof(client->input), 0);
            if (got < 0 && clipbridge_detail_retry_io()) continue;
            if (got < 0)
                return clipbridge_detail_io_error(client, "Receive Clip Bridge reply", errno);
            if (got == 0)
                return clipbridge_detail_fail(client, CLIPBRIDGE_BAD_REPLY,
                                              "Clip Bridge closed before the reply was complete");
            client->input_offset = 0;
            client->input_size = (size_t)got;
        }

        char ch = client->input[client->input_offset++];
        if (ch == '\n') {
            if (used && line[used - 1] == '\r') --used;
            line[used] = '\0';
            break;
        }
        if (ch == '\0' || used == CLIPBRIDGE_DETAIL_LINE_SIZE - 1)
            return clipbridge_detail_fail(client, CLIPBRIDGE_BAD_REPLY,
                                          "Clip Bridge reply contains NUL or exceeds the line limit");
        line[used++] = ch;
    }

    if (strncmp(line, "ERR ", 4) == 0 && line[4]) {
        const char *detail = line + 4;
        clipbridge_result result = CLIPBRIDGE_SERVER_ERROR;
        if (strcmp(detail, "mpc_not_ready") == 0) result = CLIPBRIDGE_NOT_READY;
        if (strcmp(detail, "epoch_mismatch") == 0) result = CLIPBRIDGE_EPOCH_MISMATCH;
        if (strcmp(detail, "no_clip_at_slot") == 0) result = CLIPBRIDGE_NO_CLIP;
        return clipbridge_detail_fail(client, result, detail);
    }
    return CLIPBRIDGE_OK;
}

typedef struct {
    const char *key;
    const char *value;
} clipbridge_detail_field;

/* Collect key=value tokens by name. Ignore unknown fields, including quoted
 * extensions that contain spaces. Reject duplicate recognized fields. */
static inline int clipbridge_detail_parse(char *line, const char *verb,
                                          clipbridge_detail_field *fields, size_t count) {
    size_t prefix = strlen(verb);
    if (strncmp(line, verb, prefix) != 0 || (line[prefix] != ' ' && line[prefix] != '\0'))
        return 0;
    char *cursor = line + prefix;
    while (*cursor) {
        while (*cursor == ' ') ++cursor;
        if (!*cursor) break;
        char *key = cursor;
        cursor += strcspn(cursor, "= ");
        if (*cursor != '=' || cursor == key) return 0;
        *cursor++ = '\0';
        char *value = cursor;
        if (*cursor == '"') {
            value = ++cursor;
            cursor = strchr(cursor, '"');
            if (cursor == NULL) return 0;
            *cursor++ = '\0';
            if (*cursor && *cursor != ' ') return 0;
        } else {
            cursor += strcspn(cursor, " ");
            if (cursor == value) return 0;
        }
        if (*cursor) *cursor++ = '\0';
        for (size_t i = 0; i < count; ++i) {
            if (strcmp(key, fields[i].key) != 0) continue;
            if (fields[i].value) return 0;
            fields[i].value = value;
            break;
        }
    }
    return 1;
}

static inline int clipbridge_detail_number(const char *value, int64_t min, int64_t max,
                                           int64_t *out) {
    if (!value) return 0;
    const char *digits = *value == '-' ? value + 1 : value;
    if (*digits < '0' || *digits > '9') return 0;
    char *end;
    errno = 0;
    intmax_t number = strtoimax(value, &end, 10);
    if (errno == ERANGE || *end || number < min || number > max) return 0;
    *out = (int64_t)number;
    return 1;
}

/* A valid v2 HELLO with ready=0 succeeds. Only a ready session has a usable epoch. */
static inline clipbridge_result clipbridge_hello(clipbridge_client *client, clipbridge_info *info) {
    if (!info)
        return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "HELLO needs an output");
    char line[CLIPBRIDGE_DETAIL_LINE_SIZE];
    int64_t deadline = 0;
    clipbridge_result result = clipbridge_detail_send(client, "HELLO\n", &deadline);
    if (result != CLIPBRIDGE_OK) return result;
    result = clipbridge_detail_receive(client, line, deadline);
    if (result != CLIPBRIDGE_OK) return result;

    enum {PROTO, FW, CAPS, EPOCH, REVISION, READY, COLS, ROWS, SEL_COL, SEL_ROW, SEQ_MODE};
    clipbridge_detail_field fields[] = {
        {"proto", NULL}, {"fw", NULL}, {"caps", NULL}, {"epoch", NULL}, {"rev", NULL},
        {"ready", NULL}, {"cols", NULL}, {"rows", NULL}, {"sel_col", NULL}, {"sel_row", NULL},
        {"seq_mode", NULL}
    };
    int64_t protocol, epoch, revision, ready, cols, rows, sel_col, sel_row, seq_mode;
    if (!clipbridge_detail_parse(line, "OK", fields, sizeof(fields) / sizeof(fields[0])) ||
        !clipbridge_detail_number(fields[PROTO].value, 0, UINT32_MAX, &protocol))
        return clipbridge_detail_fail(client, CLIPBRIDGE_BAD_REPLY, "Missing or malformed HELLO protocol");
    if (protocol != CLIPBRIDGE_PROTOCOL_VERSION)
        return clipbridge_detail_fail(client, CLIPBRIDGE_UNSUPPORTED_PROTOCOL, "Clip Bridge protocol v2 required");
    const char *fw = fields[FW].value;
    const char *caps = fields[CAPS].value;
    if (!fw || !*fw || strlen(fw) >= sizeof(info->firmware) ||
        !caps || strlen(caps) >= sizeof(info->capabilities) ||
        !clipbridge_detail_number(fields[READY].value, 0, 1, &ready) ||
        !clipbridge_detail_number(fields[EPOCH].value, ready, UINT32_MAX, &epoch) ||
        !clipbridge_detail_number(fields[REVISION].value, 0, UINT32_MAX, &revision) ||
        !clipbridge_detail_number(fields[COLS].value, 0, UINT32_MAX, &cols) ||
        !clipbridge_detail_number(fields[ROWS].value, 0, UINT32_MAX, &rows) ||
        !clipbridge_detail_number(fields[SEL_COL].value, -1, INT32_MAX, &sel_col) ||
        !clipbridge_detail_number(fields[SEL_ROW].value, -1, INT32_MAX, &sel_row) ||
        !clipbridge_detail_number(fields[SEQ_MODE].value, 0, 1, &seq_mode))
        return clipbridge_detail_fail(client, CLIPBRIDGE_BAD_REPLY, "Missing or malformed HELLO fields");

    info->protocol = (uint32_t)protocol;
    info->epoch = (uint32_t)epoch;
    info->revision = (uint32_t)revision;
    info->columns = (uint32_t)cols;
    info->rows = (uint32_t)rows;
    info->selected_column = (int)sel_col;
    info->selected_row = (int)sel_row;
    info->ready = (int)ready;
    info->sequence_mode = (int)seq_mode;
    strcpy(info->firmware, fw);
    strcpy(info->capabilities, caps);
    return CLIPBRIDGE_OK;
}

static inline int clipbridge_has_capability(const clipbridge_info *info, const char *name) {
    size_t length = strlen(name);
    if (!length) return 0;
    const char *token = info->capabilities;
    while (*token) {
        size_t size = strcspn(token, ",");
        if (size == length && memcmp(token, name, size) == 0) return 1;
        token += size;
        if (*token) ++token;
    }
    return 0;
}

static inline int clipbridge_detail_slot(unsigned col, unsigned row) {
    return col < 128u && row < 128u;
}

static inline int clipbridge_detail_parse_note(char *line, clipbridge_note *note) {
    enum {TICK, NOTE, VELOCITY, LENGTH, PROBABILITY};
    clipbridge_detail_field fields[] = {
        {"tick", NULL}, {"note", NULL}, {"vel", NULL}, {"len", NULL}, {"prob", NULL}
    };
    int64_t pitch, velocity, probability;
    if (!clipbridge_detail_parse(line, "NOTE", fields, sizeof(fields) / sizeof(fields[0])) ||
        !clipbridge_detail_number(fields[TICK].value, 0, INT64_MAX, &note->tick) ||
        !clipbridge_detail_number(fields[LENGTH].value, 1, INT64_MAX, &note->length) ||
        !clipbridge_detail_number(fields[NOTE].value, 0, 127, &pitch) ||
        !clipbridge_detail_number(fields[VELOCITY].value, 1, 127, &velocity) ||
        !clipbridge_detail_number(fields[PROBABILITY].value, 0, 100, &probability))
        return 0;
    note->note = (int)pitch;
    note->velocity = (int)velocity;
    note->probability = (int)probability;
    return 1;
}

/* On BUFFER_TOO_SMALL the array contains the available prefix and *count is the
 * total in this reply. The reply is fully drained and the connection can be reused.
 * On other failures *count is zero; discard any partially filled entries. */
static inline clipbridge_result clipbridge_read(clipbridge_client *client, unsigned col, unsigned row,
                                                clipbridge_note *notes, size_t capacity, size_t *count) {
    if (count) *count = 0;
    if (!clipbridge_detail_slot(col, row) || !count || (!notes && capacity))
        return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "Invalid READ slot or output");

    char command[64];
    snprintf(command, sizeof(command), "READ %u %u\n", col, row);
    int64_t deadline = 0;
    clipbridge_result result = clipbridge_detail_send(client, command, &deadline);
    if (result != CLIPBRIDGE_OK) return result;

    size_t seen = 0;
    char line[CLIPBRIDGE_DETAIL_LINE_SIZE];
    for (;;) {
        result = clipbridge_detail_receive(client, line, deadline);
        if (result != CLIPBRIDGE_OK) return result;
        if (strncmp(line, "END ", 4) == 0) {
            clipbridge_detail_field field = {"count", NULL};
            int64_t total;
            if (!clipbridge_detail_parse(line, "END", &field, 1) ||
                !clipbridge_detail_number(field.value, 0, CLIPBRIDGE_MAX_READ_NOTES, &total) ||
                (size_t)total != seen)
                return clipbridge_detail_fail(client, CLIPBRIDGE_BAD_REPLY, "Invalid READ end count");
            *count = seen;
            if (seen > capacity)
                return clipbridge_detail_fail(client, CLIPBRIDGE_BUFFER_TOO_SMALL, "Increase the READ note buffer");
            return CLIPBRIDGE_OK;
        }
        clipbridge_note note;
        if (seen == CLIPBRIDGE_MAX_READ_NOTES || !clipbridge_detail_parse_note(line, &note))
            return clipbridge_detail_fail(client, CLIPBRIDGE_BAD_REPLY, "Invalid NOTE in READ reply");
        if (seen < capacity) notes[seen] = note;
        ++seen;
    }
}

static inline clipbridge_result clipbridge_detail_ack(clipbridge_client *client, const char *command,
                                                      const char *key, int64_t max, int64_t *value) {
    char line[CLIPBRIDGE_DETAIL_LINE_SIZE];
    int64_t deadline = 0;
    clipbridge_result result = clipbridge_detail_send(client, command, &deadline);
    if (result != CLIPBRIDGE_OK) return result;
    result = clipbridge_detail_receive(client, line, deadline);
    if (result != CLIPBRIDGE_OK) return result;
    clipbridge_detail_field field = {key, NULL};
    if (!clipbridge_detail_parse(line, "OK", &field, 1) ||
        !clipbridge_detail_number(field.value, 0, max, value))
        return clipbridge_detail_fail(client, CLIPBRIDGE_BAD_REPLY, "Invalid Clip Bridge acknowledgement");
    return CLIPBRIDGE_OK;
}

static inline clipbridge_result clipbridge_detail_batch(clipbridge_client *client, const char *header,
                                                        const clipbridge_note *notes, size_t count, int replace,
                                                        uint32_t *removed, uint32_t *added) {
    /* At most 52 bytes per note line for the validated field widths below. */
    char payload[128 + 52 * CLIPBRIDGE_MAX_BATCH_NOTES];
    for (size_t i = 0; i < count; ++i) {
        const clipbridge_note *note = &notes[i];
        if (note->note < 0 || note->note > 127 || note->tick < 0 ||
            note->velocity < 1 || note->velocity > 127 || note->length < 1 ||
            note->probability < 0 || note->probability > 100)
            return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "Invalid note in write batch");
    }
    size_t pos = strlen(header);
    memcpy(payload, header, pos + 1);
    for (size_t i = 0; i < count; ++i) {
        const clipbridge_note *note = &notes[i];
        int bytes = snprintf(payload + pos, sizeof(payload) - pos, "%d %" PRId64 " %d %" PRId64 " %d\n",
                             note->note, note->tick, note->velocity, note->length, note->probability);
        if (bytes < 0 || (size_t)bytes >= sizeof(payload) - pos)
            return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "Write batch exceeds payload limit");
        pos += (size_t)bytes;
    }

    char line[CLIPBRIDGE_DETAIL_LINE_SIZE];
    int64_t deadline = 0;
    clipbridge_result result = clipbridge_detail_send(client, payload, &deadline);
    if (result != CLIPBRIDGE_OK) return result;
    result = clipbridge_detail_receive(client, line, deadline);
    if (result != CLIPBRIDGE_OK) return result;

    clipbridge_detail_field fields[] = {{replace ? "added" : "written", NULL}, {"removed", NULL}};
    int64_t inserted, deleted = 0;
    if (!clipbridge_detail_parse(line, "OK", fields, replace ? 2 : 1) ||
        !clipbridge_detail_number(fields[0].value, 0, (int64_t)count, &inserted) ||
        (replace && !clipbridge_detail_number(fields[1].value, 0, UINT32_MAX, &deleted)))
        return clipbridge_detail_fail(client, CLIPBRIDGE_BAD_REPLY, "Invalid Clip Bridge write acknowledgement");
    if (added) *added = (uint32_t)inserted;
    if (removed) *removed = (uint32_t)deleted;
    return CLIPBRIDGE_OK;
}

/* Mutations accept the epoch from a ready HELLO. Zero skips the guard.
 * Optional result counts are written on success. Check the acknowledged
 * count if your edit needs every requested note to be inserted. */
static inline clipbridge_result clipbridge_write(clipbridge_client *client, unsigned col, unsigned row,
                                                 const clipbridge_note *notes, size_t count,
                                                 uint32_t epoch, uint32_t *written) {
    if (!clipbridge_detail_slot(col, row) || !notes || !count || count > CLIPBRIDGE_MAX_BATCH_NOTES)
        return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "Invalid WRITE_BATCH slot or note count");
    char header[128];
    snprintf(header, sizeof(header), "WRITE_BATCH %u %u %zu if_epoch=%" PRIu32 "\n", col, row, count, epoch);
    return clipbridge_detail_batch(client, header, notes, count, 0, NULL, written);
}

/* Delete matching note starts in [first_tick, end_tick), then insert notes in
 * one command. Use pitch=-1 for all pitches, or first_tick=end_tick to append. */
static inline clipbridge_result clipbridge_replace(clipbridge_client *client, unsigned col, unsigned row,
                                                   int pitch, int64_t first_tick, int64_t end_tick,
                                                   const clipbridge_note *notes, size_t count,
                                                   uint32_t epoch, uint32_t *removed, uint32_t *added) {
    if (!clipbridge_detail_slot(col, row) || pitch < -1 || pitch > 127 || first_tick < 0 ||
        end_tick < first_tick || count > CLIPBRIDGE_MAX_BATCH_NOTES || (!notes && count))
        return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "Invalid REPLACE slot, range or note count");
    char header[128];
    snprintf(header, sizeof(header), "REPLACE %u %u %d %" PRId64 " %" PRId64 " %zu if_epoch=%" PRIu32 "\n",
             col, row, pitch, first_tick, end_tick, count, epoch);
    return clipbridge_detail_batch(client, header, notes, count, 1, removed, added);
}

static inline clipbridge_result clipbridge_delete(clipbridge_client *client, unsigned col, unsigned row,
                                                  int pitch, int64_t first_tick, int64_t end_tick,
                                                  uint32_t epoch, uint32_t *deleted) {
    if (!clipbridge_detail_slot(col, row) || pitch < -1 || pitch > 127 || first_tick < 0 ||
        end_tick <= first_tick)
        return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "Invalid DELETE slot or range");
    char header[128];
    snprintf(header, sizeof(header), "DELETE %u %u %d %" PRId64 " %" PRId64 " if_epoch=%" PRIu32 "\n",
             col, row, pitch, first_tick, end_tick, epoch);
    int64_t value;
    clipbridge_result result = clipbridge_detail_ack(client, header, "deleted", UINT32_MAX, &value);
    if (result == CLIPBRIDGE_OK && deleted) *deleted = (uint32_t)value;
    return result;
}

static inline clipbridge_result clipbridge_clear(clipbridge_client *client, unsigned col, unsigned row,
                                                 uint32_t epoch, uint32_t *deleted) {
    if (!clipbridge_detail_slot(col, row))
        return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "Invalid CLEAR slot");
    char header[64];
    snprintf(header, sizeof(header), "CLEAR %u %u if_epoch=%" PRIu32 "\n", col, row, epoch);
    int64_t value;
    clipbridge_result result = clipbridge_detail_ack(client, header, "deleted", UINT32_MAX, &value);
    if (result == CLIPBRIDGE_OK && deleted) *deleted = (uint32_t)value;
    return result;
}

static inline clipbridge_result clipbridge_set_length(clipbridge_client *client, unsigned col, unsigned row,
                                                      int64_t ticks, uint32_t epoch, int64_t *actual) {
    if (!clipbridge_detail_slot(col, row) || ticks < CLIPBRIDGE_MIN_LENGTH || ticks > CLIPBRIDGE_MAX_LENGTH)
        return clipbridge_detail_fail(client, CLIPBRIDGE_INVALID_ARGUMENT, "Invalid SET_LEN slot or length");
    char header[96];
    snprintf(header, sizeof(header), "SET_LEN %u %u %" PRId64 " if_epoch=%" PRIu32 "\n", col, row, ticks, epoch);
    int64_t value;
    clipbridge_result result = clipbridge_detail_ack(client, header, "len", INT64_MAX, &value);
    if (result == CLIPBRIDGE_OK && actual) *actual = value;
    return result;
}

#undef CLIPBRIDGE_DETAIL_LINE_SIZE
#endif
