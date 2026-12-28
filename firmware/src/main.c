#include "board.h"
#include "layout.h"
#include "storage.h"
#include "protocol.h"
#include "usb_console.h"
#include <libopencm3/cm3/scb.h>
#include <libopencm3/stm32/flash.h>
#include <stdint.h>

#if defined(NV_BOOT)
static void jump_to_app(void) __attribute__((noreturn));
static void jump_to_app(void){
    const uint32_t *v=(const void*)NV_APP_BASE;
    const uint32_t sp=v[0],entry=v[1];
    /* Executed before SysTick, PLL, USB or any other interrupt source is enabled. */
    __asm__ volatile ("cpsid i" ::: "memory");
    SCB_VTOR=NV_APP_BASE;
    __asm__ volatile ("dsb\n isb\n msr msp,%0\n cpsie i\n bx %1"
                      :: "r"(sp),"r"(entry):"memory");
    __builtin_unreachable();
}
#endif
int main(void){
#if defined(NV_BOOT)
    const bool boot=true;
    SCB_VTOR=NV_BOOT_BASE;
#else
    const bool boot=false;
    SCB_VTOR=NV_APP_BASE;
#endif
    board_safe();
#if defined(NV_BOOT)
    if(!board_recovery_button()&&nv_install_pending()&&nv_active_valid())jump_to_app();
#endif
    board_clock();
    /* Avoid stale flash-cache data after erase/program operations. */
    FLASH_ACR &= ~(FLASH_ACR_DCEN|FLASH_ACR_ICEN);
    FLASH_ACR |= FLASH_ACR_DCRST|FLASH_ACR_ICRST;
    FLASH_ACR &= ~(FLASH_ACR_DCRST|FLASH_ACR_ICRST);
    if(!boot)board_diag_init();
    usb_console_init(boot);
    board_led(1,true);
    char line[320],reply[256];
    while(1){
        usb_console_poll();
        if(usb_console_line(line,sizeof(line))){
            nv_action a=nv_command(line,reply,sizeof(reply),boot);
            bool sent=usb_console_send(reply);
            if(a==NV_REBOOT&&sent)usb_console_reboot();
        }
    }
}
