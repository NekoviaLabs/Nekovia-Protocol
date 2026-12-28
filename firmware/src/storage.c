#include "storage.h"
#include <libopencm3/stm32/flash.h>
#include <string.h>

#define ERR_FLAGS (FLASH_SR_OPERR|FLASH_SR_WRPERR|FLASH_SR_PGAERR|FLASH_SR_PGPERR|FLASH_SR_PGSERR)
static uint32_t length, expected_crc, received;
static bool uploading;
static const nv_header *const active=(const void*)(uintptr_t)(NV_APP_META);
static const nv_header *const stage=(const void*)(uintptr_t)(NV_STAGE_BASE);
bool nv_target_ok(void){
#ifdef NV_HOST_TEST
    return true;
#else
    /* STM32F405/407 family ID; require exactly 512 KiB for this partition map. */
    return (*(const volatile uint32_t*)0xe0042000u&0xfffu)==0x413u &&
           *(const volatile uint16_t*)0x1fff7a22u==512u;
#endif
}
uint32_t nv_active_crc(void){return nv_active_valid()?active->crc:0;}
uint32_t nv_active_size(void){return nv_active_valid()?active->length:0;}
static bool erase(unsigned n) {
    if(!nv_target_ok()||n<4||n>7)return false; /* NEVER erase boot sectors */
    flash_unlock();
    flash_clear_status_flags();
    flash_erase_sector(n, FLASH_CR_PROGRAM_X32);
    bool ok=!(FLASH_SR&ERR_FLAGS);
    flash_lock();
    return ok;
}
static bool write_words(uint32_t addr, const void *buf, size_t len,
                        uint32_t lo, uint32_t hi) {
    if(!nv_target_ok()||addr<lo||addr>=hi||len>hi-addr||(addr&3u)||(len&3u))return false;
    const uint8_t *p=buf;
    flash_unlock();
    flash_clear_status_flags();
    bool ok=true;
    for(size_t i=0;i<len;i+=4) {
        uint32_t v;
        memcpy(&v,p+i,4);
        if(*(const volatile uint32_t*)(uintptr_t)(addr+i)==v)continue;
        /* Flash can only clear bits without an erase. */
        if((*(const volatile uint32_t*)(uintptr_t)(addr+i)&v)!=v) {ok=false;break;}
        flash_program_word(addr+i,v);
        if((FLASH_SR&ERR_FLAGS)||*(const volatile uint32_t*)(uintptr_t)(addr+i)!=v) {ok=false;break;}
    }
    flash_lock();
    return ok;
}
static bool write_header(uint32_t addr, nv_header h,uint32_t lo,uint32_t hi) {
    /* Commit marker is the very last flash word programmed. */
    return write_words(addr+4,(const uint8_t*)&h+4,sizeof(h)-4,lo,hi) &&
           write_words(addr,&h.magic,4,lo,hi);
}
bool nv_active_valid(void) {return nv_image_valid(active,(const void*)(uintptr_t)(NV_APP_BASE));}
bool nv_stage_valid(void) {return nv_image_valid(stage,(const void*)(uintptr_t)(NV_STAGE_DATA));}
static bool mark_applied(void) {
    const uint32_t zero=0;
    return write_words(NV_STAGE_BASE+offsetof(nv_header,applied),&zero,4,NV_STAGE_BASE,NV_FLASH_END);
}
bool nv_install_pending(void) {
    if(!nv_target_ok())return false;
    if(!nv_stage_valid())return true; /* incomplete or corrupt stage must never erase active */
    bool av=nv_active_valid();
    if(av&&stage->applied==0u)return true;
    if(av&&active->length==stage->length&&active->crc==stage->crc)
        return mark_applied();
    nv_header h=*stage;
    h.applied=0xffffffffu;
    if(!erase(4)||!erase(5))return false;
    /* Stage resides in separate sectors and is untouched during installation. */
    if(!write_words(NV_APP_BASE,(const void*)(uintptr_t)(NV_STAGE_DATA),h.length,NV_APP_BASE,NV_APP_META))return false;
    if(!nv_vector_valid((const void*)(uintptr_t)(NV_APP_BASE),h.length)||
       nv_crc32((const void*)(uintptr_t)(NV_APP_BASE),h.length)!=h.crc)return false;
    if(!write_header(NV_APP_META,h,NV_APP_META,NV_APP_END)||!nv_active_valid())return false;
    return mark_applied();
}
bool nv_begin(uint32_t n,uint32_t crc) {
    uploading=false; received=0;
    if(!nv_target_ok())return false;
    if(n<8||n>NV_APP_MAX||(n&3u))return false;
    /* Do not discard the only recoverable image, or a committed unapplied update. */
    if(nv_stage_valid()&&(!nv_active_valid()||stage->applied!=0u))return false;
    if(!erase(6)||!erase(7))return false;
    length=n;expected_crc=crc;uploading=true;
    return true;
}
bool nv_data(uint32_t offset,const uint8_t *p,size_t n) {
    if(!uploading||!n||n>NV_CHUNK_MAX||(n&3u)||(offset&3u)||offset>length||n>length-offset)return false;
    /* ACK retransmission of an already accepted identical chunk. */
    if(offset<received)return n<=received-offset&&!memcmp((const void*)(uintptr_t)(NV_STAGE_DATA+offset),p,n);
    if(offset!=received)return false;
    if(!write_words(NV_STAGE_DATA+offset,p,n,NV_STAGE_DATA,NV_FLASH_END)){uploading=false;return false;}
    received+=(uint32_t)n;return true;
}
bool nv_finish(void) {
    if(!uploading||received!=length)return false;
    uploading=false;
    const nv_header h={NV_FLAG_MAGIC,NV_FORMAT,NV_BOARD_ID,length,expected_crc,NV_APP_BASE,0xffffffffu,0xffffffffu};
    if(!nv_image_valid(&h,(const void*)(uintptr_t)(NV_STAGE_DATA)))return false;
    return write_header(NV_STAGE_BASE,h,NV_STAGE_BASE,NV_FLASH_END)&&nv_stage_valid();
}
void nv_abort(void){uploading=false;received=0;}
uint32_t nv_received(void){return received;}
