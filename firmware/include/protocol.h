#ifndef NV_PROTOCOL_H
#define NV_PROTOCOL_H
#include <stdbool.h>
#include <stddef.h>
/* Shared command parser. Transport has no USB dependency, so a future
 * authenticated ESP32 bridge can pass line and reply over SPI. */
typedef enum { NV_RESPONSE, NV_REBOOT } nv_action;
nv_action nv_command(char *line,char *reply,size_t cap,bool boot);
#endif
