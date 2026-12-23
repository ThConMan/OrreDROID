/* The counter's right end is clear in both layouts. Its top is at y=10,
 * front lip z=-86.9. The Mart joint's origin is at the back of its base.
 * Use the counter's existing collision and leave all the reels in place. */
#if COLO_XD
enum { CASINO_FLOOR = 0x3C, CASINO_MAP = 0x01CE0200, AGATE_MAP = 0x019C0200 };
#else
enum { CASINO_FLOOR = 0x73, CASINO_MAP = 0x02100200, AGATE_MAP = 0x01DE0200 };
#endif
static const Spot CASINO_CAPSULE[] = { {-30.75f, -95.4f, 0.0f} };
static int casino_installed;

/* The two Mart maps have the same three-machine group. Its last child is
 * the single, textured machine the other two instance. The private copy
 * belongs to the room's resource group, so it leaves with the room. This
 * also puts its display lists and texture in XD's GPU-addressable memory. */
static gptr casino_model(u32 group)
{
    extern s32 HSD_ArchiveParse(gptr archive, gptr data, u32 n);
    extern gptr GSresAllocResourceAlign(u32 size, u32 align, u32 group, u32 id, gptr release);
    u32 n = 0, type;
    u8* raw = colo_game_entry("/M3_shop_1F.fsys", AGATE_MAP, &n, &type);
    const u32 offset = 0x20 + 0x269A8;
    if (!raw || n < offset + 0x40 || n > 0x200000) { free(raw); return 0; }
    const gptr archive = GSresAllocResourceAlign((n + 0x11F) & ~31u, 32, group, 0x7C0F0200, 0);
    if (!archive) { free(raw); return 0; }
    const gptr data = archive + 0x100;
    memcpy(G(data), raw, n);
    free(raw);
    if (rd32(data) != n || rd32(data + 4) < 0x269E8 || HSD_ArchiveParse(archive, data, n) < 0) return 0;
    const gptr model = data + offset;
    if (rd32(model + 4) != 0xC0000 || rd32(model + 8) || rd32(model + 12) || !rd32(model + 16)) return 0;
    for (u32 i = 0; i < 3; i++) wrf32(model + 0x20 + 4*i, 0.9f);
    wrf32(model + 0x2C, CASINO_CAPSULE->x);
    wrf32(model + 0x30, 10.0f);
    wrf32(model + 0x34, CASINO_CAPSULE->z);
    /* The soft shadow baked under the three Mart machines, narrowed to one. */
    const gptr shade = data + 0x20 + 0x24528;
    if (rd32(shade + 4) == 0x80000 && !rd32(shade + 8) && !rd32(shade + 12) && rd32(shade + 16)) {
        wrf32(shade + 0x20, 0.34f);
        wrf32(shade + 0x28, 1.65f);
        wrf32(shade + 0x2C, CASINO_CAPSULE->x);
        wrf32(shade + 0x30, 10.06f);
        wrf32(shade + 0x34, CASINO_CAPSULE->z + 1.4f);
        wr32(model + 12, shade);
    }
    return model;
}

/* floorReadMapPostFunc, after HSD relocation and before loading the room.
 * Append a leaf to the main scene so existing animation indices stay fixed. */
void colo_gamecorner_map(u32 group, u32 id, gptr scene)
{
    if (id != CASINO_MAP || !enabled()) return;
    casino_installed = 0;
    if (!scene) return;
    const gptr models = rd32(scene), set = models ? rd32(models) : 0;
    const gptr root = set ? rd32(set) : 0;
    if (!root) return;
    const gptr model = casino_model(group);
    if (!model) { colo_log("game corner: could not load the Mart capsule machine\n"); return; }
    gptr link = root + 8;
    for (int i = 0; i < 512; ++i) {
        const gptr child = rd32(link);
        if (!child || child == model) {
            wr32(link, model);
            casino_installed = 1;
            if (log_on()) colo_log("game corner: installed the counter machine\n");
            return;
        }
        link = child + 12;
    }
}
