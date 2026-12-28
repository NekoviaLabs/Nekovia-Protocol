#ifndef NV_STORAGE_H
#define NV_STORAGE_H
#include "layout.h"
bool nv_target_ok(void);
uint32_t nv_active_crc(void);
uint32_t nv_active_size(void);
bool nv_active_valid(void);
bool nv_stage_valid(void);
bool nv_install_pending(void); /* returns false on flash errors */
bool nv_begin(uint32_t length, uint32_t crc);
bool nv_data(uint32_t offset, const uint8_t *data, size_t len);
bool nv_finish(void);
void nv_abort(void);
uint32_t nv_received(void);
#endif
