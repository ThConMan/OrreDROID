/* A virtual GBA on a socket, from a Gen 3 save alone (gba_virtual.c). */
#ifndef COLO_GBA_VIRTUAL_H
#define COLO_GBA_VIRTUAL_H
#include "colo.h"
typedef struct VGba VGba;
VGba* vgba_new(const char* save_path, char* err, size_t errlen);
void vgba_free(VGba* v);
void vgba_reset(VGba* v);                              /* power on */
int vgba_listening(const VGba* v, u64 now);            /* answering the cable (JOY Bus mode) */
int vgba_joybus(VGba* v, u8 data[5], u64 now);         /* a command: the reply's length, 0 none */
void vgba_describe(const VGba* v, char* out, size_t n);
#endif
