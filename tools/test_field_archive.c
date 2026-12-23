/* cc -std=c11 -Wall -Wextra tools/test_field_archive.c -o /tmp/test_field_archive && /tmp/test_field_archive */
#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef uint32_t u32, gptr;
static unsigned char memory[8 * 2 * 1024 * 1024 + 32];
static unsigned allocated;
static gptr resources[2][10];
static int full;
#define G(address) (memory + (address))
#define colo_log(...) ((void)0)

static gptr colo_low_alloc(u32 size)
{
    gptr addr = allocated + 32;
    allocated += size;
    assert(addr + size <= sizeof memory);
    return addr;
}
static gptr GSresGetResource(u32 group, u32 id) { return resources[group][id]; }
static void GSresRegisterResource(gptr p, u32 group, u32 id, u32 release)
{
    assert(!release && !resources[group][id]);
    if (!full) resources[group][id] = p;
}
#include "../host/field_archive.inc"

int main(void)
{
    assert(!colo_field_archive(0, 0, 0x60));
    assert(!colo_field_archive(0, 0, UINT32_MAX));
    assert(!allocated);
    /* The four failed loads from the report. The two groups may share ids. */
    gptr first = colo_field_archive(0, 1, 361728);
    assert(first && first % 32 == 0);
    memset(G(first), 42, 361728);
    assert(!colo_field_archive(0, 1, 361728));
    assert(colo_field_archive(1, 1, 940544) != 0);
    assert(colo_field_archive(1, 2, 732064) != 0);
    assert(colo_field_archive(1, 3, 636992) != 0);
    for (unsigned i = 4; i <= 7; ++i) assert(colo_field_archive(1, i, 1024));
    assert(!colo_field_archive(1, 8, 1024));
    assert(*G(first) == 42);
    /* GSres drops caller-owned buffers without freeing them. A failed registration
     * must neither return an unregistered archive nor strand its slot. */
    resources[0][1] = 0;
    full = 1;
    assert(!colo_field_archive(1, 8, 1024));
    full = 0;
    assert(colo_field_archive(1, 8, 1024) == first);
    assert(!*G(first));
    for (unsigned i = 0; i < 1000; ++i) {
        resources[1][8] = 0;
        assert(colo_field_archive(1, 8, 1024) == first);
    }
    assert(allocated == 16 * 1024 * 1024);
    return 0;
}
