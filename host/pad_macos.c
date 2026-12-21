/* macOS: which buses Nintendo Switch Pro Controllers (057e:2009) are on right now, read from the
 * I/O Registry before SDL starts (pad.cpp, colo_pad_early_init). Reading the registry opens no
 * device and needs no permission.
 *
 * Kept apart from colo.h so the IOKit and CoreFoundation headers meet nothing of the game's. */
#if defined(__APPLE__) && defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
int colo_macos_switch_pro_buses(void) { return 0; }   /* Apple's GameController framework reads every controller */
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <strings.h>

static long registry_number(io_service_t s, CFStringRef key)
{
    long v = -1;
    CFTypeRef n = IORegistryEntryCreateCFProperty(s, key, kCFAllocatorDefault, 0);
    if (n && CFGetTypeID(n) == CFNumberGetTypeID() && !CFNumberGetValue((CFNumberRef)n, kCFNumberLongType, &v)) v = -1;
    if (n) CFRelease(n);
    return v;
}

/* 1: one is on USB, 2: one is on Bluetooth (kIOHIDTransportKey "Bluetooth", or "Bluetooth Low
 * Energy"), 4: one is on something else; 0 for none */
int colo_macos_switch_pro_buses(void)
{
    io_iterator_t it = 0;
    /* 0 is the default main port (kIOMasterPortDefault before macOS 12, kIOMainPortDefault after);
     * IOServiceGetMatchingServices takes the matching dictionary's reference */
    if (IOServiceGetMatchingServices(0, IOServiceMatching(kIOHIDDeviceKey), &it) != KERN_SUCCESS) return 0;
    int buses = 0;
    io_service_t s;
    while ((s = IOIteratorNext(it)) != 0) {
        if (registry_number(s, CFSTR(kIOHIDVendorIDKey)) == 0x057e && registry_number(s, CFSTR(kIOHIDProductIDKey)) == 0x2009) {
            char transport[64] = "";
            CFTypeRef t = IORegistryEntryCreateCFProperty(s, CFSTR(kIOHIDTransportKey), kCFAllocatorDefault, 0);
            if (t && CFGetTypeID(t) == CFStringGetTypeID())
                CFStringGetCString((CFStringRef)t, transport, sizeof transport, kCFStringEncodingUTF8);
            if (t) CFRelease(t);
            buses |= !strncasecmp(transport, "Bluetooth", 9) ? 2 : !strcasecmp(transport, "USB") ? 1 : 4;
        }
        IOObjectRelease(s);
    }
    IOObjectRelease(it);
    return buses;
}
#else
typedef int colo_pad_macos_unused;   /* only macOS has anything here */
#endif
