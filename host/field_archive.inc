/* Field archives live until GSres releases their group. A crowded or fragmented heap can fail
 * several loads in a row (Outskirt Stand and its shop in co-op, Dec 15). Only on failure, lend
 * a buffer as for the imported field hero. GSres wraps it with no heap handle. Reuse it once
 * its exact registration has gone away, including when another floor uses the same id. */
gptr colo_field_archive(u32 group, u32 id, u32 total)
{
    enum { CAPACITY = 2 * 1024 * 1024 };
    static struct { gptr buffer; u32 group, id; } slots[8];
    if (total <= 0x60 || total > CAPACITY || GSresGetResource(group, id)) return 0;
    for (size_t i = 0; i < sizeof slots / sizeof slots[0]; ++i) {
        gptr buffer = slots[i].buffer;
        if (buffer && GSresGetResource(slots[i].group, slots[i].id) == buffer) continue;
        if (!buffer) slots[i].buffer = buffer = colo_low_alloc(CAPACITY);
        GSresRegisterResource(buffer, group, id, 0);
        if (GSresGetResource(group, id) != buffer) return 0;
        slots[i].group = group;
        slots[i].id = id;
        memset(G(buffer), 0, total);
        colo_log("field: archive %x/%x (%u bytes) outside the floor heap\n", group, id, total);
        return buffer;
    }
    return 0;
}
