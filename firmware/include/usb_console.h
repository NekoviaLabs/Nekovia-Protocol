#ifndef NV_USB_CONSOLE_H
#define NV_USB_CONSOLE_H
#include <stdbool.h>
#include <stddef.h>
void usb_console_init(bool boot);
void usb_console_poll(void);
bool usb_console_line(char *out,size_t cap);
bool usb_console_send(const char *text);
void usb_console_reboot(void) __attribute__((noreturn));
#endif
