#include "usb_console.h"
#include "board.h"
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/cm3/scb.h>
#include <libopencm3/usb/usbd.h>
#include <libopencm3/usb/cdc.h>
#include <libopencm3/usb/dwc/otg_fs.h>
#include <string.h>
#include <stdint.h>

#define RX_EP 0x01
#define TX_EP 0x82
#define NOTIFY_EP 0x83
#define RING 1024u
/* pid.codes PRIVATE TEST PID: never sell, manufacture or redistribute devices
 * using this test VID/PID. It is not globally unique. Allocate production IDs. */
static const struct usb_device_descriptor dev={
    .bLength=USB_DT_DEVICE_SIZE,.bDescriptorType=USB_DT_DEVICE,.bcdUSB=0x0200,
    .bDeviceClass=USB_CLASS_CDC,.bDeviceSubClass=0,.bDeviceProtocol=0,
    .bMaxPacketSize0=64,.idVendor=0x1209,.idProduct=0x0001,
    .bcdDevice=0x0001,.iManufacturer=1,.iProduct=2,.iSerialNumber=3,.bNumConfigurations=1
};
static const struct usb_endpoint_descriptor comm_ep[]={{
    .bLength=USB_DT_ENDPOINT_SIZE,.bDescriptorType=USB_DT_ENDPOINT,
    .bEndpointAddress=NOTIFY_EP,.bmAttributes=USB_ENDPOINT_ATTR_INTERRUPT,
    .wMaxPacketSize=16,.bInterval=16
}};
static const struct usb_endpoint_descriptor data_ep[]={
    {.bLength=USB_DT_ENDPOINT_SIZE,.bDescriptorType=USB_DT_ENDPOINT,.bEndpointAddress=RX_EP,
     .bmAttributes=USB_ENDPOINT_ATTR_BULK,.wMaxPacketSize=64,.bInterval=0},
    {.bLength=USB_DT_ENDPOINT_SIZE,.bDescriptorType=USB_DT_ENDPOINT,.bEndpointAddress=TX_EP,
     .bmAttributes=USB_ENDPOINT_ATTR_BULK,.wMaxPacketSize=64,.bInterval=0}
};
static const struct {
    struct usb_cdc_header_descriptor header;
    struct usb_cdc_call_management_descriptor call;
    struct usb_cdc_acm_descriptor acm;
    struct usb_cdc_union_descriptor u;
} __attribute__((packed)) functional={
    .header={.bFunctionLength=sizeof(struct usb_cdc_header_descriptor),.bDescriptorType=CS_INTERFACE,
             .bDescriptorSubtype=USB_CDC_TYPE_HEADER,.bcdCDC=0x0110},
    .call={.bFunctionLength=sizeof(struct usb_cdc_call_management_descriptor),.bDescriptorType=CS_INTERFACE,
           .bDescriptorSubtype=USB_CDC_TYPE_CALL_MANAGEMENT,.bmCapabilities=0,.bDataInterface=1},
    .acm={.bFunctionLength=sizeof(struct usb_cdc_acm_descriptor),.bDescriptorType=CS_INTERFACE,
          .bDescriptorSubtype=USB_CDC_TYPE_ACM,.bmCapabilities=2},
    .u={.bFunctionLength=sizeof(struct usb_cdc_union_descriptor),.bDescriptorType=CS_INTERFACE,
        .bDescriptorSubtype=USB_CDC_TYPE_UNION,.bControlInterface=0,.bSubordinateInterface0=1}
};
static const struct usb_interface_descriptor comm={
    .bLength=USB_DT_INTERFACE_SIZE,.bDescriptorType=USB_DT_INTERFACE,.bInterfaceNumber=0,
    .bAlternateSetting=0,.bNumEndpoints=1,.bInterfaceClass=USB_CLASS_CDC,
    .bInterfaceSubClass=USB_CDC_SUBCLASS_ACM,.bInterfaceProtocol=USB_CDC_PROTOCOL_AT,
    .iInterface=0,.endpoint=comm_ep,.extra=&functional,.extralen=sizeof(functional)
};
static const struct usb_interface_descriptor data={
    .bLength=USB_DT_INTERFACE_SIZE,.bDescriptorType=USB_DT_INTERFACE,.bInterfaceNumber=1,
    .bAlternateSetting=0,.bNumEndpoints=2,.bInterfaceClass=USB_CLASS_DATA,
    .bInterfaceSubClass=0,.bInterfaceProtocol=0,.iInterface=0,.endpoint=data_ep
};
static const struct usb_interface ifaces[]={
    {.num_altsetting=1,.altsetting=&comm},{.num_altsetting=1,.altsetting=&data}
};
static const struct usb_config_descriptor cfg={
    .bLength=USB_DT_CONFIGURATION_SIZE,.bDescriptorType=USB_DT_CONFIGURATION,
    .wTotalLength=0,.bNumInterfaces=2,.bConfigurationValue=1,.iConfiguration=0,
    .bmAttributes=0x80,.bMaxPower=100,.interface=ifaces
};
static char serial[25];
static const char *strings[]={"Nekovia Labs","Nekovia Protocol diagnostic",serial};
static struct usb_cdc_line_coding coding={115200,0,0,8};
static usbd_device *usb;
static uint8_t control[128];
static char ring[RING], line[320];
static unsigned head,tail,count,llen;
static bool configured,discard,overflow;
static void usb_reset(void){configured=false;head=tail=count=llen=0;discard=overflow=false;}
static void rx_cb(usbd_device *d,uint8_t ep){
    (void)ep;char packet[64];uint16_t n=usbd_ep_read_packet(d,RX_EP,packet,sizeof(packet));
    if(n>RING-count){overflow=true;head=tail=count=0;llen=0;discard=true;return;}
    for(unsigned i=0;i<n;++i){ring[head]=packet[i];head=(head+1)%RING;++count;}
}
static enum usbd_request_return_codes control_cb(usbd_device *d,struct usb_setup_data *req,
        uint8_t **buf,uint16_t *len,usbd_control_complete_callback *complete){
    (void)d;(void)complete;
    if(req->wIndex!=0)return USBD_REQ_NOTSUPP;
    switch(req->bRequest){
    case USB_CDC_REQ_SET_CONTROL_LINE_STATE: return USBD_REQ_HANDLED;
    case USB_CDC_REQ_SET_LINE_CODING:
        if(*len!=sizeof(coding))return USBD_REQ_NOTSUPP;
        memcpy(&coding,*buf,sizeof(coding));return USBD_REQ_HANDLED;
    case USB_CDC_REQ_GET_LINE_CODING:
        *buf=(uint8_t*)&coding;*len=sizeof(coding);return USBD_REQ_HANDLED;
    default:return USBD_REQ_NOTSUPP;
    }
}
static void set_cfg(usbd_device *d,uint16_t val){
    usb_reset();if(val!=1)return;
    usbd_ep_setup(d,RX_EP,USB_ENDPOINT_ATTR_BULK,64,rx_cb);
    usbd_ep_setup(d,TX_EP,USB_ENDPOINT_ATTR_BULK,64,0);
    usbd_ep_setup(d,NOTIFY_EP,USB_ENDPOINT_ATTR_INTERRUPT,16,0);
    usbd_register_control_callback(d,USB_REQ_TYPE_CLASS|USB_REQ_TYPE_INTERFACE,
        USB_REQ_TYPE_TYPE|USB_REQ_TYPE_RECIPIENT,control_cb);
    configured=true;
}
void usb_console_init(bool boot){
    static const char hex[]="0123456789ABCDEF";
    const volatile uint8_t *uid=(const void*)0x1fff7a10;
    for(unsigned i=0;i<12;i++){serial[2*i]=hex[uid[i]>>4];serial[2*i+1]=hex[uid[i]&15];}
    serial[24]=0;
    if(boot)strings[1]="Nekovia Protocol recovery";
    gpio_mode_setup(GPIOA,GPIO_MODE_AF,GPIO_PUPD_NONE,GPIO11|GPIO12);
    gpio_set_af(GPIOA,GPIO_AF10,GPIO11|GPIO12);
    gpio_set_output_options(GPIOA,GPIO_OTYPE_PP,GPIO_OSPEED_100MHZ,GPIO11|GPIO12);
    usb=usbd_init(&otgfs_usb_driver,&dev,&cfg,strings,3,control,sizeof(control));
    /* PA9 is RS232 TX on this board, not USB VBUS sense. Self-sense disabled.
       During private tests use the documented USB power jumper / single power source. */
    OTG_FS_GCCFG=(OTG_FS_GCCFG&~(OTG_GCCFG_VBUSASEN|OTG_GCCFG_VBUSBSEN))|OTG_GCCFG_NOVBUSSENS;
    usbd_register_set_config_callback(usb,set_cfg);
    usbd_register_reset_callback(usb,usb_reset);
}
void usb_console_poll(void){usbd_poll(usb);}
bool usb_console_line(char *out,size_t cap){
    if(overflow){overflow=false;usb_console_send("ERR RX_OVERFLOW\n");}
    while(count){
        char ch=ring[tail];tail=(tail+1)%RING;--count;
        if(ch=='\n'){
            if(discard){discard=false;llen=0;continue;}
            if(llen>=cap){llen=0;usb_console_send("ERR LINE_TOO_LONG\n");continue;}
            memcpy(out,line,llen);out[llen]=0;llen=0;return true;
        }
        if(ch=='\r')continue;
        if(discard)continue;
        if(ch<32||ch>126||llen>=sizeof(line)-1){discard=true;llen=0;continue;}
        line[llen++]=ch;
    }
    return false;
}
bool usb_console_send(const char *text){
    size_t n=strlen(text);
    uint32_t started=board_millis();
    while(n&&configured){
        size_t chunk=n>64?64:n;
        uint16_t sent=usbd_ep_write_packet(usb,TX_EP,text,(uint16_t)chunk);
        if(sent){text+=sent;n-=sent;}
        usbd_poll(usb);
        if((uint32_t)(board_millis()-started)>2000)return false;
    }
    return n==0;
}
void usb_console_reboot(void){
    /* Give the final ACK time to reach the host before disconnect. */
    uint32_t start=board_millis();
    while((uint32_t)(board_millis()-start)<100)usbd_poll(usb);
    usbd_disconnect(usb,true);
    start=board_millis();while((uint32_t)(board_millis()-start)<100){}
    scb_reset_system();while(1){}
}
