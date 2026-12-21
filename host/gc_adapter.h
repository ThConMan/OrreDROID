/* GameCube adapters in Wii U mode (Nintendo WUP-028, Mayflash and other copies; USB 057e:0337),
 * read by the port itself (gc_adapter.cpp). pad.cpp mixes each adapter port into the game's
 * controller of the same number. */
#pragma once

/* A port's latest report: the button bytes as the adapter sends them, the sticks minus where
 * they rested when plugged in, and the raw trigger travel. */
struct GcAdapterInput {
    int b1, b2;         /* A B X Y Left Right Down Up / Start Z R L (low bits first) */
    int lx, ly, cx, cy; /* about -100..100 */
    int lt, rt;         /* 0..255 */
};

/* Starts the thread that finds and reads the adapter (not with COLO_NO_GC_ADAPTER=1). */
void gc_adapter_start();
/* Port 0-3's controller; false while none is plugged in there. */
bool gc_adapter_read(int port, GcAdapterInput* in);
/* Runs or stops the motor of port 0-3's controller. */
void gc_adapter_rumble(int port, bool on);
/* At exit: gives the thread time to stop the motors. */
void gc_adapter_flush_rumble();
