#include "layout.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    assert(nv_crc32("123456789",9)==0xcbf43926u);
    uint8_t data[64]={0};
    uint32_t sp=NV_SRAM_END,entry=NV_APP_BASE+9;
    memcpy(data,&sp,4);memcpy(data+4,&entry,4);
    nv_header h={NV_FLAG_MAGIC,NV_FORMAT,NV_BOARD_ID,sizeof(data),
                 nv_crc32(data,sizeof(data)),NV_APP_BASE,0xffffffffu,0xffffffffu};
    assert(nv_image_valid(&h,data));
    data[8]^=1;assert(!nv_image_valid(&h,data));data[8]^=1;
    h.magic=0xffffffffu;assert(!nv_image_valid(&h,data));h.magic=NV_FLAG_MAGIC;
    h.length=NV_APP_MAX+4;assert(!nv_header_valid(&h));h.length=sizeof(data);
    h.board^=1;assert(!nv_header_valid(&h));h.board=NV_BOARD_ID;
    entry=NV_BOOT_BASE+9;memcpy(data+4,&entry,4);assert(!nv_vector_valid(data,sizeof(data)));
    printf("C layout/CRC/vector tests PASS\n");
    return 0;
}
