/* Symbols sms_gx expects from the Super Mario Sunshine port it came from; neutral here. */
#include "colo.h"
#include <math.h>
void port_ptr32_trap(const void* p) { colo_fatal("pointer above 4 GiB stored in a 32-bit slot: %p", p); }
float sms_msl_sinf(float x) { return sinf(x); }
float sms_msl_cosf(float x) { return cosf(x); }
