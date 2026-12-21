/* Port: __OSBusClock is the OS global at 0x800000F8 (the CodeWarrior `: address` form is not C). */
#ifndef _DOLPHIN_OSCLOCK_H_
#define _DOLPHIN_OSCLOCK_H_
#include "dolphin/types.h"
#define __OSBusClock (*(u32*)0x800000F8)
