#include "layout.h"
#include <string.h>

uint32_t nv_crc32(const void *data, size_t len) {
    const uint8_t *p = data;
    uint32_t crc = 0xffffffffu;
    while (len--) {
        crc ^= *p++;
        for (unsigned j = 0; j < 8; ++j)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
static uint32_t rd32(const uint8_t *b) {
    return (uint32_t)b[0] | (uint32_t)b[1]<<8 |
           (uint32_t)b[2]<<16 | (uint32_t)b[3]<<24;
}
bool nv_vector_valid(const void *data, uint32_t len) {
    if (len < 8 || len > NV_APP_MAX || (len & 3u)) return false;
    const uint8_t *p = data;
    uint32_t sp=rd32(p), reset=rd32(p+4), pc=reset & ~1u;
    return sp > NV_SRAM_START && sp <= NV_SRAM_END && !(sp & 7u) &&
           (reset & 1u) && pc >= NV_APP_BASE+8 && pc < NV_APP_BASE+len;
}
bool nv_header_valid(const nv_header *h) {
    return h->magic == NV_FLAG_MAGIC && h->format == NV_FORMAT &&
           h->board == NV_BOARD_ID && h->target == NV_APP_BASE &&
           h->reserved == 0xffffffffu && h->length >= 8 &&
           h->length <= NV_APP_MAX && !(h->length & 3u);
}
bool nv_image_valid(const nv_header *h, const void *data) {
    return nv_header_valid(h) && nv_vector_valid(data,h->length) &&
           nv_crc32(data,h->length)==h->crc;
}
