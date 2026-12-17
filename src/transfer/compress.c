#include <zlib.h>
#include "compress.h"

size_t compress_bound_size(size_t input_size) {
    return (size_t)compressBound((uLong)input_size);
}

int compress_chunk(const void *src, size_t src_size, void *dst, size_t *dst_size) {
    uLongf out_size = (uLongf)*dst_size;

    if (compress2(dst, &out_size, src, (uLong)src_size, Z_DEFAULT_COMPRESSION) != Z_OK) {
        return -1;
    }
    *dst_size = (size_t)out_size;
    return 0;
}

int decompress_chunk(const void *src, size_t src_size, void *dst, size_t *dst_size) {
    uLongf out_size = (uLongf)*dst_size;

    if (uncompress(dst, &out_size, src, (uLong)src_size) != Z_OK) {
        return -1;
    }
    *dst_size = (size_t)out_size;
    return 0;
}