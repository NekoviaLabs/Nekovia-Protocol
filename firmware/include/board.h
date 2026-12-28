#ifndef NV_BOARD_H
#define NV_BOARD_H
#include <stdint.h>
#include <stdbool.h>
void board_safe(void);
void board_clock(void);
bool board_recovery_button(void);
uint32_t board_millis(void);
void board_led(unsigned n,bool on);
unsigned board_buttons(void);
bool board_sd_present(void);
void board_diag_init(void);
bool board_usart_test(bool rs485);
bool board_can_test(unsigned channel);
bool board_phy_probe(uint8_t *address,uint16_t *id1,uint16_t *id2,bool *link);
#endif
