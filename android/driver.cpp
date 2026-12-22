// Vulkan through a driver the app brings (Mesa's Turnip) in place of the phone's own: libadrenotools opens the system's
// loader onto it. A library of its own, opened only when that driver is wanted (glvk_device.cpp): libadrenotools looks
// through the system's linker as it loads, which a phone that doesn't need it should never do.
#include <adrenotools/driver.h>
#include <dlfcn.h>

extern "C" __attribute__((visibility("default")))
void* orre_open_driver(const char* folder, const char* name, const char* hooks)   // (both folders end in a slash)
{
    return adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, nullptr, hooks, folder, name, nullptr, nullptr);
}
