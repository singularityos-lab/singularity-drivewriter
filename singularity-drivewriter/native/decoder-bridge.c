#define _GNU_SOURCE
#include "decoder-bridge.h"

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
#include <lzma.h>
#include <zstd.h>

struct _DwDecoder {
    int kind;
    const char *error;
    int frame_done;
    lzma_stream xz;
    ZSTD_DStream *zstd;
    z_stream gzip;
};

int
dw_decoder_available (int kind)
{
    return kind == DW_KIND_XZ || kind == DW_KIND_ZSTD || kind == DW_KIND_GZIP;
}

DwDecoder *
dw_decoder_new (int kind)
{
    if (!dw_decoder_available (kind))
        return NULL;
    DwDecoder *decoder = calloc (1, sizeof (DwDecoder));
    if (decoder == NULL)
        return NULL;
    decoder->kind = kind;
    if (kind == DW_KIND_XZ) {
        lzma_stream init = LZMA_STREAM_INIT;
        decoder->xz = init;
        if (lzma_stream_decoder (&decoder->xz, UINT64_MAX, LZMA_CONCATENATED) != LZMA_OK) {
            free (decoder);
            return NULL;
        }
    }
    if (kind == DW_KIND_ZSTD) {
        decoder->zstd = ZSTD_createDStream ();
        if (decoder->zstd == NULL || ZSTD_isError (ZSTD_initDStream (decoder->zstd))) {
            if (decoder->zstd != NULL)
                ZSTD_freeDStream (decoder->zstd);
            free (decoder);
            return NULL;
        }
    }
    if (kind == DW_KIND_GZIP && inflateInit2 (&decoder->gzip, 31) != Z_OK) {
        free (decoder);
        return NULL;
    }
    return decoder;
}

static const char *
xz_message (lzma_ret ret)
{
    switch (ret) {
    case LZMA_MEM_ERROR:
    case LZMA_MEMLIMIT_ERROR:
        return "not enough memory to decompress";
    case LZMA_FORMAT_ERROR:
        return "not an xz file";
    case LZMA_OPTIONS_ERROR:
        return "unsupported xz options";
    case LZMA_DATA_ERROR:
        return "the compressed data is corrupt";
    case LZMA_BUF_ERROR:
        return "the compressed data ends too early";
    default:
        return "xz decoding failed";
    }
}

int
dw_decoder_step (DwDecoder *decoder, const uint8_t *input, size_t input_length, size_t *consumed, uint8_t *output, size_t output_length, size_t *produced, int finish)
{
    *consumed = 0;
    *produced = 0;
    if (decoder->kind == DW_KIND_XZ) {
        decoder->xz.next_in = input;
        decoder->xz.avail_in = input_length;
        decoder->xz.next_out = output;
        decoder->xz.avail_out = output_length;
        lzma_ret ret = lzma_code (&decoder->xz, finish ? LZMA_FINISH : LZMA_RUN);
        *consumed = input_length - decoder->xz.avail_in;
        *produced = output_length - decoder->xz.avail_out;
        if (ret == LZMA_STREAM_END)
            return DW_STEP_END;
        if (ret == LZMA_OK)
            return DW_STEP_OK;
        if (ret == LZMA_BUF_ERROR && !finish)
            return DW_STEP_OK;
        decoder->error = xz_message (ret);
        return DW_STEP_ERROR;
    }
    if (decoder->kind == DW_KIND_ZSTD) {
        ZSTD_inBuffer in = { input, input_length, 0 };
        ZSTD_outBuffer out = { output, output_length, 0 };
        size_t ret = ZSTD_decompressStream (decoder->zstd, &out, &in);
        *consumed = in.pos;
        *produced = out.pos;
        if (ZSTD_isError (ret)) {
            decoder->error = ZSTD_getErrorName (ret);
            return DW_STEP_ERROR;
        }
        if (in.pos > 0 || out.pos > 0)
            decoder->frame_done = ret == 0;
        if (finish && in.pos == input_length) {
            if (decoder->frame_done)
                return DW_STEP_END;
            if (out.pos == 0) {
                decoder->error = "the compressed data ends too early";
                return DW_STEP_ERROR;
            }
        }
        return DW_STEP_OK;
    }
    if (decoder->kind == DW_KIND_GZIP) {
        decoder->gzip.next_in = (Bytef *) input;
        decoder->gzip.avail_in = (uInt) input_length;
        decoder->gzip.next_out = output;
        decoder->gzip.avail_out = (uInt) output_length;
        int ret = inflate (&decoder->gzip, Z_NO_FLUSH);
        *consumed = input_length - decoder->gzip.avail_in;
        *produced = output_length - decoder->gzip.avail_out;
        if (ret == Z_STREAM_END)
            return DW_STEP_END;
        if (ret == Z_OK || ret == Z_BUF_ERROR)
            return DW_STEP_OK;
        decoder->error = ret == Z_MEM_ERROR ? "Not enough memory" : "Invalid compressed data";
        return DW_STEP_ERROR;
    }
    decoder->error = "this compression is not supported";
    return DW_STEP_ERROR;
}

const char *
dw_decoder_error (DwDecoder *decoder)
{
    return decoder->error != NULL ? decoder->error : "decoding failed";
}

void
dw_decoder_free (DwDecoder *decoder)
{
    if (decoder == NULL)
        return;
    if (decoder->kind == DW_KIND_XZ)
        lzma_end (&decoder->xz);
    if (decoder->kind == DW_KIND_ZSTD && decoder->zstd != NULL)
        ZSTD_freeDStream (decoder->zstd);
    if (decoder->kind == DW_KIND_GZIP)
        inflateEnd (&decoder->gzip);
    free (decoder);
}

int64_t
dw_xz_uncompressed_size (int fd)
{
    struct stat st;
    if (fstat (fd, &st) != 0 || st.st_size < 2 * LZMA_STREAM_HEADER_SIZE)
        return -1;
    uint8_t footer[LZMA_STREAM_HEADER_SIZE];
    if (pread (fd, footer, sizeof footer, st.st_size - LZMA_STREAM_HEADER_SIZE) != (ssize_t) sizeof footer)
        return -1;
    lzma_stream_flags flags;
    if (lzma_stream_footer_decode (&flags, footer) != LZMA_OK)
        return -1;
    if (flags.backward_size > (lzma_vli) (st.st_size - 2 * LZMA_STREAM_HEADER_SIZE) || flags.backward_size > 64 * 1024 * 1024)
        return -1;
    size_t length = (size_t) flags.backward_size;
    uint8_t *buffer = malloc (length > 0 ? length : 1);
    if (buffer == NULL)
        return -1;
    int64_t result = -1;
    if (pread (fd, buffer, length, st.st_size - LZMA_STREAM_HEADER_SIZE - length) == (ssize_t) length) {
        lzma_index *index = NULL;
        uint64_t limit = UINT64_MAX;
        size_t pos = 0;
        if (lzma_index_buffer_decode (&index, &limit, NULL, buffer, &pos, length) == LZMA_OK) {
            if (lzma_index_file_size (index) == (lzma_vli) st.st_size)
                result = (int64_t) lzma_index_uncompressed_size (index);
            lzma_index_end (index, NULL);
        }
    }
    free (buffer);
    return result;
}

int64_t
dw_zstd_content_size (const uint8_t *head, size_t length)
{
    unsigned long long size = ZSTD_getFrameContentSize (head, length);
    if (size == ZSTD_CONTENTSIZE_UNKNOWN || size == ZSTD_CONTENTSIZE_ERROR)
        return -1;
    return (int64_t) size;
}
