#include "board.h"
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/cm3/systick.h>
#include <libopencm3/stm32/usart.h>
#include <libopencm3/stm32/can.h>
#include <libopencm3/stm32/syscfg.h>
#include <libopencm3/ethernet/mac_stm32fxx7.h>

static volatile uint32_t ticks;
void sys_tick_handler(void){++ticks;}
uint32_t board_millis(void){return ticks;}
static bool elapsed(uint32_t since,uint32_t delay){return (uint32_t)(ticks-since)>=delay;}
void board_safe(void) {
    rcc_periph_clock_enable(RCC_GPIOA);rcc_periph_clock_enable(RCC_GPIOB);
    rcc_periph_clock_enable(RCC_GPIOC);rcc_periph_clock_enable(RCC_GPIOD);
    rcc_periph_clock_enable(RCC_GPIOE);
    /* Set data latches before output mode; CAN TX recessive, RS485 driver disabled. */
    gpio_clear(GPIOD,GPIO7);
    gpio_mode_setup(GPIOD,GPIO_MODE_OUTPUT,GPIO_PUPD_NONE,GPIO7);
    gpio_set(GPIOD,GPIO1|GPIO5);gpio_set(GPIOB,GPIO6);gpio_set(GPIOA,GPIO9);
    gpio_mode_setup(GPIOD,GPIO_MODE_OUTPUT,GPIO_PUPD_NONE,GPIO1|GPIO5);
    gpio_mode_setup(GPIOB,GPIO_MODE_OUTPUT,GPIO_PUPD_NONE,GPIO6);
    gpio_mode_setup(GPIOA,GPIO_MODE_OUTPUT,GPIO_PUPD_NONE,GPIO9);
    gpio_set(GPIOE,GPIO13|GPIO14|GPIO15);
    gpio_mode_setup(GPIOE,GPIO_MODE_OUTPUT,GPIO_PUPD_NONE,GPIO13|GPIO14|GPIO15);
    gpio_mode_setup(GPIOE,GPIO_MODE_INPUT,GPIO_PUPD_PULLUP,GPIO10|GPIO11|GPIO12);
    gpio_mode_setup(GPIOD,GPIO_MODE_INPUT,GPIO_PUPD_PULLUP,GPIO3);
}
void board_clock(void) {
    /* Verified published schematic: 25 MHz crystal. PLL USB = 48 MHz. */
    rcc_clock_setup_pll(&rcc_hse_25mhz_3v3[RCC_CLOCK_3V3_168MHZ]);
    systick_set_clocksource(STK_CSR_CLKSOURCE_AHB);
    systick_set_reload(168000-1);
    systick_clear();systick_interrupt_enable();systick_counter_enable();
}
bool board_recovery_button(void){return !gpio_get(GPIOE,GPIO10);}
void board_led(unsigned n,bool on) {
    if(n<1||n>3)return;
    const uint16_t p=(uint16_t)(GPIO13<<(n-1));
    if(on)gpio_clear(GPIOE,p);else gpio_set(GPIOE,p);
}
unsigned board_buttons(void){return ((~gpio_port_read(GPIOE))>>10)&7u;}
bool board_sd_present(void){return !gpio_get(GPIOD,GPIO3);}
static void uart_setup(uint32_t u,uint32_t port,uint16_t pins){
    gpio_mode_setup(port,GPIO_MODE_AF,GPIO_PUPD_PULLUP,pins);
    gpio_set_af(port,GPIO_AF7,pins);
    usart_disable(u);usart_set_baudrate(u,115200);usart_set_databits(u,8);
    usart_set_stopbits(u,USART_STOPBITS_1);usart_set_parity(u,USART_PARITY_NONE);
    usart_set_flow_control(u,USART_FLOWCONTROL_NONE);usart_set_mode(u,USART_MODE_TX_RX);usart_enable(u);
}
void board_diag_init(void) {
    rcc_periph_clock_enable(RCC_USART1);rcc_periph_clock_enable(RCC_USART2);
    /* Explicit test initializes TX/RX AF; no auto traffic. */
    rcc_periph_clock_enable(RCC_CAN1);rcc_periph_clock_enable(RCC_CAN2);
}
bool board_usart_test(bool rs485){
    const uint32_t u=rs485?USART2:USART1, port=rs485?GPIOD:GPIOA;
    const uint16_t pins=rs485?(GPIO5|GPIO6):(GPIO9|GPIO10);
    const uint16_t tx=rs485?GPIO5:GPIO9;
    const uint8_t payload[]={0x55,0xaa,0x4e,0x56};
    bool ok=true;
    uart_setup(u,port,pins);
    /* Clear stale receive data/errors. */
    (void)USART_SR(u);(void)USART_DR(u);
    if(rs485)gpio_set(GPIOD,GPIO7);
    uint32_t t=board_millis();
    for(unsigned i=0;i<sizeof(payload);i++){
        while(!(USART_SR(u)&USART_SR_TXE)){
            if(elapsed(t,100)){ok=false;goto done;}
        }
        usart_send(u,payload[i]);
        if(!rs485){
            uint32_t rt=board_millis();
            while(!(USART_SR(u)&USART_SR_RXNE)){
                if(elapsed(rt,500)){ok=false;goto done;}
            }
            if((USART_SR(u)&(USART_SR_ORE|USART_SR_FE|USART_SR_NE))||usart_recv(u)!=payload[i]){ok=false;goto done;}
        }
    }
    while(!(USART_SR(u)&USART_SR_TC)){
        if(elapsed(t,100)){ok=false;goto done;}
    }
    if(!rs485)goto done;
    gpio_clear(GPIOD,GPIO7);
    t=board_millis();
    for(unsigned i=0;i<sizeof(payload);i++){
        while(!(USART_SR(u)&USART_SR_RXNE)){
            if(elapsed(t,500)){ok=false;goto done;}
        }
        if((USART_SR(u)&(USART_SR_ORE|USART_SR_FE|USART_SR_NE))||usart_recv(u)!=payload[i]){ok=false;goto done;}
    }
done:
    gpio_clear(GPIOD,GPIO7);usart_disable(u);
    gpio_set(port,tx);gpio_mode_setup(port,GPIO_MODE_OUTPUT,GPIO_PUPD_NONE,tx);
    gpio_mode_setup(port,GPIO_MODE_INPUT,GPIO_PUPD_NONE,pins&~tx);
    return ok;
}
bool board_can_test(unsigned channel){
    if(channel!=1&&channel!=2)return false;
    const uint32_t c=channel==1?CAN1:CAN2;
    /* TX remains GPIO HIGH, not connected to CAN controller. Silent internal loopback. */
    can_reset(c);
    if(can_init(c,false,true,false,false,false,false,CAN_BTR_SJW_1TQ,
                CAN_BTR_TS1_11TQ,CAN_BTR_TS2_2TQ,6,true,true))return false;
    CAN_FMR(CAN1)|=CAN_FMR_FINIT;
    CAN_FMR(CAN1)=(CAN_FMR(CAN1)&~CAN_FMR_CAN2SB_MASK)|(14u<<CAN_FMR_CAN2SB_SHIFT);
    CAN_FMR(CAN1)&=~CAN_FMR_FINIT;
    can_filter_id_mask_32bit_init(channel==1?0:14,0,0,0,true);
    uint8_t tx[]={0x4e,0x56,0x01,0x55};
    if(can_transmit(c,0x123,false,false,sizeof(tx),tx)<0)return false;
    uint32_t t=board_millis();
    while(!can_fifo_pending(c,0))if(elapsed(t,100))return false;
    uint32_t id;bool ext,rtr;uint8_t fmi,n,rx[8];uint16_t stamp;
    can_receive(c,0,true,&id,&ext,&rtr,&fmi,&n,rx,&stamp);
    return id==0x123&&!ext&&!rtr&&n==sizeof(tx)&&rx[0]==tx[0]&&rx[1]==tx[1]&&rx[2]==tx[2]&&rx[3]==tx[3];
}
static bool mdio_read(uint8_t phy,uint8_t reg,uint16_t *value){
    uint32_t t=board_millis();
    while(ETH_MACMIIAR&ETH_MACMIIAR_MB)if(elapsed(t,50))return false;
    ETH_MACMIIAR=ETH_MACMIIAR_CR_HCLK_DIV_102|((uint32_t)phy<<11)|((uint32_t)reg<<6)|ETH_MACMIIAR_MB;
    t=board_millis();
    while(ETH_MACMIIAR&ETH_MACMIIAR_MB)if(elapsed(t,50))return false;
    *value=(uint16_t)ETH_MACMIIDR;return true;
}
bool board_phy_probe(uint8_t *address,uint16_t *id1,uint16_t *id2,bool *link){
    /* MDIO management only. Never enable MAC TX, DMA or network transmission. */
    rcc_periph_clock_enable(RCC_SYSCFG);rcc_periph_clock_enable(RCC_ETHMAC);
    gpio_mode_setup(GPIOA,GPIO_MODE_AF,GPIO_PUPD_NONE,GPIO2);
    gpio_set_af(GPIOA,GPIO_AF11,GPIO2);
    gpio_mode_setup(GPIOC,GPIO_MODE_AF,GPIO_PUPD_NONE,GPIO1);
    gpio_set_af(GPIOC,GPIO_AF11,GPIO1);
    for(uint8_t addr=0;addr<32;addr++){
        uint16_t a,b,s;
        if(!mdio_read(addr,2,&a)||!mdio_read(addr,3,&b))return false;
        if(a==0||a==0xffff||b==0||b==0xffff)continue;
        if(!mdio_read(addr,1,&s)||!mdio_read(addr,1,&s))return false; /* latched-low link */
        *address=addr;*id1=a;*id2=b;*link=(s&4)!=0;return true;
    }
    return false;
}
