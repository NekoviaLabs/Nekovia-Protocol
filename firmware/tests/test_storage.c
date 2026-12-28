#define _GNU_SOURCE
#include "storage.h"
#include <libopencm3/stm32/flash.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <sys/mman.h>
#include <stdint.h>
uint32_t FLASH_SR;
static unsigned operations, fail_at;
static bool unlocked;
void flash_unlock(void){unlocked=true;}
void flash_lock(void){unlocked=false;}
void flash_clear_status_flags(void){FLASH_SR=0;}
static bool fail(void){if(++operations==fail_at){FLASH_SR=FLASH_SR_OPERR;return true;}return false;}
void flash_erase_sector(uint8_t n,uint32_t size){
    assert(unlocked&&size==FLASH_CR_PROGRAM_X32&&n>=4&&n<=7);
    if(fail())return;
    static const uint32_t offset[]={0x10000,0x20000,0x40000,0x60000,0x80000};
    memset((void*)(uintptr_t)(NV_BOOT_BASE+offset[n-4]),0xff,offset[n-3]-offset[n-4]);
}
void flash_program_word(uint32_t addr,uint32_t data){
    assert(unlocked&&addr>=NV_APP_BASE&&addr<NV_FLASH_END&&!(addr&3u));
    if(fail())return;
    uint32_t *p=(void*)(uintptr_t)addr;
    assert((*p&data)==data);*p=data;
}
static void image(uint8_t *p,uint8_t fill){
    memset(p,fill,64);
    uint32_t v[]={NV_SRAM_END,NV_APP_BASE+9};memcpy(p,v,8);
}
static void load_factory(const uint8_t *p){
    memset((void*)(uintptr_t)NV_BOOT_BASE,0xff,NV_FLASH_END-NV_BOOT_BASE);
    /* Sentinel protects boot from any accidental operation. */
    memset((void*)(uintptr_t)NV_BOOT_BASE,0x87,NV_APP_BASE-NV_BOOT_BASE);
    memcpy((void*)(uintptr_t)NV_APP_BASE,p,64);
    nv_header h={NV_FLAG_MAGIC,NV_FORMAT,NV_BOARD_ID,64,nv_crc32(p,64),NV_APP_BASE,0xffffffffu,0xffffffffu};
    memcpy((void*)(uintptr_t)NV_APP_META,&h,sizeof(h));
    operations=fail_at=0;assert(nv_active_valid());
}
static void upload(const uint8_t *p){
    assert(nv_begin(64,nv_crc32(p,64)));
    assert(!nv_data(32,p+32,32));
    assert(nv_data(0,p,32));assert(nv_received()==32);
    assert(nv_data(0,p,32));assert(nv_received()==32);
    assert(nv_data(32,p+32,32));
    assert(nv_finish());assert(nv_stage_valid());
}
int main(void){
    void *base=mmap((void*)(uintptr_t)NV_BOOT_BASE,NV_FLASH_END-NV_BOOT_BASE,
                    PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(base==(void*)(uintptr_t)NV_BOOT_BASE);
    uint8_t old[64],next[64];image(old,0x12);image(next,0x34);
    load_factory(old);
    assert(nv_begin(64,nv_crc32(next,64)));assert(nv_data(0,next,32));
    assert(!nv_finish());assert(nv_active_valid());assert(!nv_stage_valid());
    assert(nv_install_pending());assert(nv_active_crc()==nv_crc32(old,64));
    assert(nv_begin(64,nv_crc32(next,64)^1));assert(nv_data(0,next,64));
    assert(!nv_finish());assert(nv_active_valid());assert(!nv_stage_valid());
    upload(next);
    assert(!nv_begin(64,nv_crc32(old,64))); /* pending update protected */
    operations=0;assert(nv_install_pending());
    unsigned total=operations;assert(total>3&&nv_active_crc()==nv_crc32(next,64));
    /* For every possible erase/program interruption, leave staging untouched
       and retry. Simulates an abort at operation boundary; no hardware claim. */
    for(unsigned cut=1;cut<=total;cut++){
        load_factory(old);upload(next);
        operations=0;fail_at=cut;
        (void)nv_install_pending();
        assert(nv_stage_valid());
        fail_at=0;operations=0;
        assert(nv_install_pending());assert(nv_active_valid());
        assert(nv_active_crc()==nv_crc32(next,64));
        for(unsigned i=0;i<NV_APP_BASE-NV_BOOT_BASE;i++)
            assert(((uint8_t*)base)[i]==0x87);
    }
    printf("Storage simulation PASS: %u install interruption points, CRC failures, bounds and duplicate blocks\n",total);
    munmap(base,NV_FLASH_END-NV_BOOT_BASE);
}
