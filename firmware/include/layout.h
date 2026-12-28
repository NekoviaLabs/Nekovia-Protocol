#ifndef NV_LAYOUT_H
#define NV_LAYOUT_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define NV_BOOT_BASE   UINT32_C(0x08000000)
#define NV_APP_BASE    UINT32_C(0x08010000)
#define NV_APP_END     UINT32_C(0x08040000)
#define NV_STAGE_BASE  UINT32_C(0x08040000)
#define NV_FLAG_MAGIC  UINT32_C(0x5055564E) /* NVUP, little endian */
#define NV_FORMAT      UINT32_C(1)
#define NV_BOARD_ID    UINT32_C(0x4070E601)
#define NV_HDR_SIZE    32u
#define NV_APP_META    (NV_APP_END - NV_HDR_SIZE)
#define NV_APP_MAX     (NV_APP_META - NV_APP_BASE)
#define NV_STAGE_DATA  (NV_STAGE_BASE + NV_HDR_SIZE)
#define NV_FLASH_END   UINT32_C(0x08080000)
#define NV_SRAM_START  UINT32_C(0x20000000)
#define NV_SRAM_END    UINT32_C(0x20020000)
#define NV_CHUNK_MAX   128u
#define NV_VERSION     "0.0.1-dev.1"

typedef struct {
    uint32_t magic, format, board, length, crc, target, reserved, applied;
} nv_header;
_Static_assert(sizeof(nv_header) == NV_HDR_SIZE, "manifest layout");
uint32_t nv_crc32(const void *data, size_t len);
bool nv_vector_valid(const void *data, uint32_t len);
bool nv_header_valid(const nv_header *h);
bool nv_image_valid(const nv_header *h, const void *data);
#endif
