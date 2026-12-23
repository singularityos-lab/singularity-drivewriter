#define _GNU_SOURCE
#include "decoder-bridge.h"

#include <errno.h>
#include <fcntl.h>
#include <openssl/evp.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum {
    STAGE_NONE = 0,
    STAGE_READ = 1,
    STAGE_WRITE = 2,
    STAGE_FULL = 3,
    STAGE_DECODE = 4,
    STAGE_INCOMPLETE = 5
};

enum { INPUT_SIZE = 256 * 1024 };

typedef struct {
    int fd;
    DwDecoder *decoder;
    int ended;
    int input_ended;
    size_t input_at;
    size_t input_length;
    _Atomic uint64_t position;
    uint8_t input[INPUT_SIZE];
} DwSource;

typedef struct {
    EVP_MD_CTX *context;
    char text[EVP_MAX_MD_SIZE * 2 + 1];
} DwHash;

typedef struct {
    _Atomic uint64_t bytes;
    _Atomic uint64_t position;
    _Atomic int32_t references;
} DwMeter;

uint64_t sinty_dw_meter_new (void) {
    DwMeter *meter = calloc (1, sizeof (DwMeter));
    if (meter != NULL) atomic_store (&meter->references, 1);
    return (uint64_t) (uintptr_t) meter;
}

uint64_t sinty_dw_meter_retain (uint64_t handle) {
    DwMeter *meter = (DwMeter *) (uintptr_t) handle;
    if (meter != NULL) atomic_fetch_add (&meter->references, 1);
    return handle;
}

void sinty_dw_meter_release (uint64_t handle) {
    DwMeter *meter = (DwMeter *) (uintptr_t) handle;
    if (meter != NULL && atomic_fetch_sub (&meter->references, 1) == 1) free (meter);
}

void sinty_dw_meter_set (uint64_t handle, uint64_t bytes, uint64_t position) {
    DwMeter *meter = (DwMeter *) (uintptr_t) handle;
    if (meter == NULL) return;
    atomic_store (&meter->bytes, bytes);
    atomic_store (&meter->position, position);
}

uint64_t sinty_dw_meter_bytes (uint64_t handle) {
    DwMeter *meter = (DwMeter *) (uintptr_t) handle;
    return meter != NULL ? atomic_load (&meter->bytes) : 0;
}

uint64_t sinty_dw_meter_position (uint64_t handle) {
    DwMeter *meter = (DwMeter *) (uintptr_t) handle;
    return meter != NULL ? atomic_load (&meter->position) : 0;
}

uint64_t sinty_dw_buffer (uint64_t size) {
    return (uint64_t) (uintptr_t) malloc (size > 0 ? size : 1);
}

void sinty_dw_buffer_free (uint64_t buffer) {
    free ((void *) (uintptr_t) buffer);
}

uint64_t sinty_dw_source_new (int32_t fd, int32_t kind) {
    DwSource *source = calloc (1, sizeof (DwSource));
    if (source == NULL) return 0;
    source->fd = fd;
    if (kind != 0) {
        source->decoder = dw_decoder_new (kind);
        if (source->decoder == NULL) {
            free (source);
            return 0;
        }
    }
    return (uint64_t) (uintptr_t) source;
}

void sinty_dw_source_free (uint64_t handle) {
    DwSource *source = (DwSource *) (uintptr_t) handle;
    if (source == NULL) return;
    if (source->fd >= 0) close (source->fd);
    dw_decoder_free (source->decoder);
    free (source);
}

uint64_t sinty_dw_source_position (uint64_t handle) {
    DwSource *source = (DwSource *) (uintptr_t) handle;
    return source != NULL ? atomic_load (&source->position) : 0;
}

const char *sinty_dw_source_error (uint64_t handle) {
    DwSource *source = (DwSource *) (uintptr_t) handle;
    return source != NULL && source->decoder != NULL ? dw_decoder_error (source->decoder) : "";
}

static ssize_t read_some (DwSource *source, void *target, size_t size) {
    ssize_t count;
    do count = read (source->fd, target, size); while (count < 0 && errno == EINTR);
    if (count > 0) atomic_fetch_add (&source->position, (uint64_t) count);
    return count;
}

int64_t sinty_dw_source_read (uint64_t handle, uint64_t address, uint64_t size, int32_t *stage, int32_t *code) {
    DwSource *source = (DwSource *) (uintptr_t) handle;
    uint8_t *buffer = (uint8_t *) (uintptr_t) address;
    uint64_t filled = 0;
    *stage = STAGE_NONE;
    *code = 0;
    while (filled < size) {
        if (source->decoder == NULL) {
            ssize_t count = read_some (source, buffer + filled, size - filled);
            if (count < 0) {
                *stage = STAGE_READ;
                *code = errno;
                return -1;
            }
            if (count == 0) break;
            filled += (uint64_t) count;
            continue;
        }
        if (source->ended) break;
        if (source->input_at == source->input_length && !source->input_ended) {
            ssize_t count = read_some (source, source->input, INPUT_SIZE);
            if (count < 0) {
                *stage = STAGE_READ;
                *code = errno;
                return -1;
            }
            source->input_at = 0;
            source->input_length = (size_t) count;
            source->input_ended = count == 0;
        }
        size_t consumed = 0, produced = 0;
        size_t waiting = source->input_length - source->input_at;
        size_t room = size - filled > 1 << 30 ? 1 << 30 : (size_t) (size - filled);
        int result = dw_decoder_step (source->decoder, source->input + source->input_at, waiting, &consumed, buffer + filled, room, &produced, source->input_ended);
        source->input_at += consumed;
        filled += produced;
        if (result == DW_STEP_ERROR) {
            *stage = STAGE_DECODE;
            return -1;
        }
        if (result == DW_STEP_END) source->ended = 1;
        else if (consumed == 0 && produced == 0 && source->input_ended) {
            *stage = STAGE_INCOMPLETE;
            return -1;
        }
    }
    return (int64_t) filled;
}

uint64_t sinty_dw_hash_new (int32_t wide) {
    DwHash *hash = calloc (1, sizeof (DwHash));
    if (hash == NULL) return 0;
    hash->context = EVP_MD_CTX_new ();
    if (hash->context == NULL || EVP_DigestInit_ex (hash->context, wide ? EVP_sha512 () : EVP_sha256 (), NULL) != 1) {
        EVP_MD_CTX_free (hash->context);
        free (hash);
        return 0;
    }
    return (uint64_t) (uintptr_t) hash;
}

void sinty_dw_hash_update (uint64_t handle, uint64_t address, uint64_t size) {
    DwHash *hash = (DwHash *) (uintptr_t) handle;
    EVP_DigestUpdate (hash->context, (void *) (uintptr_t) address, size);
}

const char *sinty_dw_hash_text (uint64_t handle) {
    static const char digits[] = "0123456789abcdef";
    DwHash *hash = (DwHash *) (uintptr_t) handle;
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    EVP_DigestFinal_ex (hash->context, digest, &length);
    for (unsigned int i = 0; i < length; i++) {
        hash->text[i * 2] = digits[digest[i] >> 4];
        hash->text[i * 2 + 1] = digits[digest[i] & 15];
    }
    hash->text[length * 2] = '\0';
    return hash->text;
}

void sinty_dw_hash_free (uint64_t handle) {
    DwHash *hash = (DwHash *) (uintptr_t) handle;
    if (hash == NULL) return;
    EVP_MD_CTX_free (hash->context);
    free (hash);
}

int32_t sinty_dw_write_all (int32_t fd, uint64_t address, uint64_t size, int32_t *code) {
    const uint8_t *buffer = (const uint8_t *) (uintptr_t) address;
    uint64_t offset = 0;
    *code = 0;
    while (offset < size) {
        ssize_t count = write (fd, buffer + offset, size - offset);
        if (count < 0) {
            if (errno == EINTR) continue;
            *code = errno;
            return errno == ENOSPC || errno == EFBIG ? STAGE_FULL : STAGE_WRITE;
        }
        if (count == 0) return STAGE_FULL;
        offset += (uint64_t) count;
    }
    return STAGE_NONE;
}

int32_t sinty_dw_sync (int32_t fd) {
    if (fsync (fd) == 0 || errno == EINVAL) return 0;
    return errno;
}

int32_t sinty_dw_rewind (int32_t fd) {
    posix_fadvise (fd, 0, 0, POSIX_FADV_DONTNEED);
    return lseek (fd, 0, SEEK_SET) < 0 ? errno : 0;
}

int64_t sinty_dw_read (int32_t fd, uint64_t address, uint64_t size, int32_t *code) {
    ssize_t count;
    do count = read (fd, (void *) (uintptr_t) address, size); while (count < 0 && errno == EINTR);
    *code = count < 0 ? errno : 0;
    return count;
}

int32_t sinty_dw_open (const char *path, int32_t *code) {
    int fd = open (path, O_RDONLY | O_CLOEXEC);
    *code = fd < 0 ? errno : 0;
    return fd;
}

int64_t sinty_dw_zstd_size (int32_t fd) {
    enum { HEAD_SIZE = 0x8800 };
    uint8_t *head = malloc (HEAD_SIZE);
    if (head == NULL) return -1;
    size_t filled = 0;
    while (filled < HEAD_SIZE) {
        ssize_t count = read (fd, head + filled, HEAD_SIZE - filled);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        filled += (size_t) count;
    }
    int64_t size = dw_zstd_content_size (head, filled);
    free (head);
    return size;
}

void sinty_dw_close (int32_t fd) {
    close (fd);
}
