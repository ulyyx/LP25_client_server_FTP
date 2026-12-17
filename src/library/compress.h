#ifndef COMPRESS_H
#define COMPRESS_H
#include <stddef.h>

size_t compress_bound_size(size_t input_size);

int compress_chunk(const void *src, size_t src_size, void *dst, size_t *dst_size);
int decompress_chunk(const void *src, size_t src_size, void *dst, size_t *dst_size);

#endif