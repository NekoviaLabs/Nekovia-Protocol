#ifndef MOCK_FLASH_H
#define MOCK_FLASH_H
#include <stdint.h>
extern uint32_t FLASH_SR;
#define FLASH_SR_OPERR 2u
#define FLASH_SR_WRPERR 16u
#define FLASH_SR_PGAERR 32u
#define FLASH_SR_PGPERR 64u
#define FLASH_SR_PGSERR 128u
#define FLASH_CR_PROGRAM_X32 2u
void flash_unlock(void);
void flash_lock(void);
void flash_clear_status_flags(void);
void flash_erase_sector(uint8_t,uint32_t);
void flash_program_word(uint32_t,uint32_t);
#endif
