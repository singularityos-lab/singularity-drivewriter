#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct _DwDecoder DwDecoder;

enum {
    DW_KIND_XZ = 1,
    DW_KIND_ZSTD = 2,
    DW_KIND_GZIP = 3
};

enum {
    DW_STEP_ERROR = -1,
    DW_STEP_OK = 0,
    DW_STEP_END = 1
};

int dw_decoder_available (int kind);
DwDecoder *dw_decoder_new (int kind);
int dw_decoder_step (DwDecoder *decoder, const uint8_t *input, size_t input_length, size_t *consumed, uint8_t *output, size_t output_length, size_t *produced, int finish);
const char *dw_decoder_error (DwDecoder *decoder);
void dw_decoder_free (DwDecoder *decoder);
int64_t dw_xz_uncompressed_size (int fd);
int64_t dw_zstd_content_size (const uint8_t *head, size_t length);
