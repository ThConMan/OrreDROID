/* The battle camera's animation, forgotten once its camera is released (Colosseum).
 *
 * The camera remembers the animation it plays by its resource's key (lbl_80478C40, the camera's state: group at +0xD0,
 * id at +0xD4), and the next camera animation stops it first (cameraPlayOffsetAnime and cameraPlayAnime, through
 * GScameraStopAnimation). It looks the key up in its group, and where that finds nothing, by its id in any group
 * (GSresFindById). A move's or an effect's own camera is one of its sequence's resources (fn_801DC5F0: group 0x4E20, id
 * the next of wazaSequenceSysGetResID's numbers, which count up from 1 for the whole session), released with the
 * sequence (wazaSequenceFree, fn_800F9210).
 *
 * Usually the camera has stopped it by then: a sequence's end stops its camera (fn_801D3034). But a sequence without a
 * camera of its own takes the battle camera over without stopping the animation before it (battleCameraStartWaza), and
 * then its own end stops nothing. A snag does that: the ball's last shake has a camera, the trainer's next sequence
 * (0x57) has none, and the snagged Pokemon's sequences go with it once it is caught. The camera still named the last
 * shake's camera, 0x4E20 and a number, and the next camera animation (with a full party, the one right after "Gotcha!",
 * wsCmdF0's battleCameraSelect) looked for that number in every group. Most times nothing has it; the game's own
 * resources in group 0 that do (the sound's buffers 0x406 and 0x407, its listener 0x7D0) were stopped as a camera, and
 * the game panicked in HSD_CObjGetEyePosition (assertion "cobj", their word at +0xC zero) or crashed on what was there.
 * The console's game does the same; which number the shake's camera gets depends on everything played since the game
 * started. Player report df559890 (Dec 8): a snag of a Shadow Tropius with a full party.
 *
 * Here, once a sequence's resource is released (fn_800F9210, one; fn_800F915C, the group) and the camera's animation
 * was it, the camera forgets it, as cameraStopAnime leaves the camera (group and id 0, which it reads as the game's
 * main camera at 0, 0), which is what the sequence's end would have done without the other sequence in between.
 * Nothing is stopped: the camera that played it is gone. A release a resource's callback refuses leaves it there, and
 * the camera's key with it. Only group 0x4E20's: its ids are the counter's, which other groups' resources can have,
 * while another group's camera is a disc file's, whose id (file, type 0x18, index) nothing else has; and the field's
 * camera animations (cameraPlayAnime, mode 4) rely on a released one finding nothing: cameraUpdate then puts the
 * camera back as it was (the title screen's group 0x12 goes so at the start), which a key of 0, 0 would not do.
 * Each one forgotten is logged (in the battles tried, once a snag: the Pokemon caught). */
#include "colo.h"

enum { CAMERA_STATE = 0x80478C40u, ANIM_GROUP = 0xD0, ANIM_ID = 0xD4, SEQUENCE_GROUP = 0x4E20 };

extern gptr GSresGetResource(u32 group, u32 id);
extern void __real_fn_800F9210(u32 group, u32 id);
extern void __real_fn_800F915C(u32 group);

/* the camera's animation was this group's (and this id's, where whole is 0), released: forget it */
static void forget(u32 group, u32 id, int whole)
{
    if (group != SEQUENCE_GROUP) return;
    const gptr state = rd32(CAMERA_STATE);
    if (!state) return;
    const u32 g = rd32(state + ANIM_GROUP), i = rd32(state + ANIM_ID);
    if ((!g && !i) || g != group || (!whole && i != id)) return;
    if (GSresGetResource(g, i)) return;   /* (its callback kept it) */
    wr32(state + ANIM_GROUP, 0);
    wr32(state + ANIM_ID, 0);
    colo_log("camera: its animation %x:%x was released while it played; forgotten\n", g, i);
}

void __wrap_fn_800F9210(u32 group, u32 id)
{
    __real_fn_800F9210(group, id);
    forget(group, id, 0);
}

void __wrap_fn_800F915C(u32 group)
{
    __real_fn_800F915C(group);
    forget(group, 0, 1);
}
