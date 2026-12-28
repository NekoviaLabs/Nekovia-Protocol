#include "protocol.h"
#include "layout.h"
#include "storage.h"
#include "board.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>

static bool parse_u32(const char *s,unsigned base,uint32_t *p){
    if(!s||!*s)return false;
    uint32_t v=0;
    for(;*s;s++){
        unsigned digit;
        if(*s>='0'&&*s<='9')digit=*s-'0';
        else if(*s>='a'&&*s<='f')digit=*s-'a'+10;
        else if(*s>='A'&&*s<='F')digit=*s-'A'+10;
        else return false;
        if(digit>=base||v>(UINT32_MAX-digit)/base)return false;
        v=v*base+digit;
    }
    *p=v;return true;
}
static bool decode_hex(const char *s,uint8_t *out,size_t *n){
    if(!s)return false;
    size_t l=strlen(s);
    if(!l||(l&7u)||l>NV_CHUNK_MAX*2)return false;
    *n=l/2;
    for(size_t i=0;i<*n;i++){
        char pair[]={s[i*2],s[i*2+1],0};uint32_t v;
        if(!parse_u32(pair,16,&v))return false;
        out[i]=(uint8_t)v;
    }
    return true;
}
static void status(char *r,size_t cap,const char *name,bool ok){
    snprintf(r,cap,"OK TEST %s %s\n",name,ok?"PASS":"FAIL");
}
nv_action nv_command(char *line,char *r,size_t cap,bool boot){
    char *cmd=strtok(line," "),*a=strtok(NULL," "),*b=strtok(NULL," "),*c=strtok(NULL," ");
    if(!cmd){snprintf(r,cap,"ERR EMPTY\n");return NV_RESPONSE;}
    if(!strcmp(cmd,"INFO")&&!a){
        snprintf(r,cap,"OK NEKOVIA mode=%s version=%s board=4070E601 max=%lu target_ok=%u active_size=%lu active_crc=%08lx transport=USB_CDC wifi=NOT_IMPLEMENTED\n",
                 boot?"BOOT":"APP",NV_VERSION,(unsigned long)NV_APP_MAX,(unsigned)nv_target_ok(),(unsigned long)nv_active_size(),(unsigned long)nv_active_crc());
    }else if(!strcmp(cmd,"BEGIN")&&a&&b&&!c){
        uint32_t n,crc;
        bool ok=parse_u32(a,10,&n)&&parse_u32(b,16,&crc)&&nv_begin(n,crc);
        snprintf(r,cap,"%s\n",ok?"OK BEGIN":"ERR BEGIN");
    }else if(!strcmp(cmd,"DATA")&&a&&b&&!c){
        uint32_t offset;uint8_t data[NV_CHUNK_MAX];size_t n;
        bool ok=parse_u32(a,10,&offset)&&decode_hex(b,data,&n)&&nv_data(offset,data,n);
        if(ok)snprintf(r,cap,"OK DATA %lu\n",(unsigned long)nv_received());
        else snprintf(r,cap,"ERR DATA\n");
    }else if(!strcmp(cmd,"END")&&!a){
        snprintf(r,cap,"%s\n",nv_finish()?"OK READY":"ERR IMAGE");
    }else if(!strcmp(cmd,"ABORT")&&!a){
        nv_abort();snprintf(r,cap,"OK ABORT\n");
    }else if(!strcmp(cmd,"REBOOT")&&!a){
        snprintf(r,cap,"OK REBOOT\n");return NV_REBOOT;
    }else if(!boot&&!strcmp(cmd,"STATUS")&&!a){
        snprintf(r,cap,"OK buttons=%u sd_present=%u flash=512K active=%u staged=%u rs232=MANUAL rs485=MANUAL can=INTERNAL_ONLY eth=MDIO_ONLY sd=DETECT_ONLY\n",
                 board_buttons(),board_sd_present(),nv_active_valid(),nv_stage_valid());
    }else if(!boot&&!strcmp(cmd,"LED")&&a&&b&&!c){
        uint32_t led,on;
        if(parse_u32(a,10,&led)&&parse_u32(b,10,&on)&&led>=1&&led<=3&&on<=1){
            board_led((unsigned)led,on!=0);snprintf(r,cap,"OK LED\n");
        }else snprintf(r,cap,"ERR LED\n");
    }else if(!boot&&!strcmp(cmd,"TEST")&&a&&!c){
        if(!strcmp(a,"CAN1")&&!b)status(r,cap,"CAN1_INTERNAL_LOOPBACK",board_can_test(1));
        else if(!strcmp(a,"CAN2")&&!b)status(r,cap,"CAN2_INTERNAL_LOOPBACK",board_can_test(2));
        else if(!strcmp(a,"RS232")&&b&&!strcmp(b,"BENCH"))status(r,cap,"RS232_EXTERNAL_LOOPBACK",board_usart_test(false));
        else if(!strcmp(a,"RS485")&&b&&!strcmp(b,"BENCH"))status(r,cap,"RS485_EXTERNAL_ECHO",board_usart_test(true));
        else if(!strcmp(a,"ETH")&&!b){
            uint8_t phy;uint16_t id1,id2;bool link;
            if(board_phy_probe(&phy,&id1,&id2,&link))
                snprintf(r,cap,"OK TEST PHY_MDIO PASS addr=%u id=%04x:%04x link=%u IP=NOT_TESTED\n",phy,id1,id2,link);
            else status(r,cap,"PHY_MDIO",false);
        }else if(!strcmp(a,"SD")&&!b){
            snprintf(r,cap,"OK TEST SD_DETECT %s READ=NOT_TESTED WRITE=NOT_TESTED\n",board_sd_present()?"INSERTED":"ABSENT");
        }else snprintf(r,cap,"ERR TEST (RS232/RS485 require BENCH)\n");
    }else snprintf(r,cap,"ERR COMMAND\n");
    return NV_RESPONSE;
}
