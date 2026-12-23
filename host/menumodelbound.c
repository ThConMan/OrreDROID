/* The summary's, the PC's and the other menus' Pokemon are framed by their model's box (_menuPokemonModelSetupView:
 * the camera stands back by the bigger of its width and height). The box was made when the model loaded
 * (fn_800EB268, on its idle's first frame), around every mesh the model has, before its material animations are linked
 * (GSmodelLinkTexAnimToAnim), so a mesh the idle hides by its material's alpha counted as well: a Battle Revolution model
 * swaps meshes that way (tools/pbr2pkx/convert.py visibility_tracks), and Honchkrow's spread wings, hidden while it
 * stands, made a box three times as wide as the bird shown, which the menus showed tiny (player report, Dec 18 2026).
 * The game's own models hide nothing that way (none of their menu boxes change).
 *
 * So before a menu frames its model, the box is made again on the same frame with the idle's materials in place, and a
 * mesh whose material is all but see-through on it (alpha under 1/255) is left out. Only the menus' models: a model in
 * the field or a battle keeps its box as the game made it. COLOSSEUM only: XD's models carry their boxes (the .dat's
 * bound_box, which tools/pbr2pkx/boundbox.py makes without the hidden meshes) and its GSmodelRecalculateBound keeps
 * them. */
#include "colo.h"

enum {
    CURRENT_DOBJ = 0x8047B264u,   /* HSD_DObjSetCurrent's: the display object whose meshes GSmodelParse is handing on */
    DOBJ_MOBJ = 0x08, MOBJ_MAT = 0x0C, MAT_ALPHA = 0x0C,
    MENU_IS_SEQUENCE = 0x14, MENU_HANDLE = 0x24,   /* _menuPokemonModelSetupView's model: a sequence (a Pokemon) or not */
};
#define SEEN 0.004f   /* (1/255: the add-on writes alpha keys in 255ths) */

static int seen_only;   /* making a menu model's box: see-through meshes are left out */
static int skipped;

extern void __real__modelBoundPObj__FP9_HSD_PObjP5GSmtxP5GSmtxP5GSmtxPv(gptr pobj, gptr vmtx, gptr pmtx, gptr smtx, gptr arg);
void __wrap__modelBoundPObj__FP9_HSD_PObjP5GSmtxP5GSmtxP5GSmtxPv(gptr pobj, gptr vmtx, gptr pmtx, gptr smtx, gptr arg)
{
    if (seen_only) {
        const gptr dobj = rd32(CURRENT_DOBJ), mobj = dobj ? rd32(dobj + DOBJ_MOBJ) : 0, mat = mobj ? rd32(mobj + MOBJ_MAT) : 0;
        if (mat && rdf32(mat + MAT_ALPHA) < SEEN) { skipped++; return; }
    }
    __real__modelBoundPObj__FP9_HSD_PObjP5GSmtxP5GSmtxP5GSmtxPv(pobj, vmtx, pmtx, smtx, arg);
}

extern gptr wazaSequenceOwnerGetModel(gptr owner);
extern gptr GSmodelGetBound(gptr model);
extern void GSmodelRecalculateBound(gptr model);
extern s32 __real__menuPokemonModelSetupView(gptr obj);
s32 __wrap__menuPokemonModelSetupView(gptr obj)
{
    const gptr model = obj && rd8(obj + MENU_IS_SEQUENCE) ? wazaSequenceOwnerGetModel(rd32(obj + MENU_HANDLE)) : 0;
    if (model) {
        /* the bound (GSmodel +0x4C): its corners as the load left them, kept for a model that hides nothing */
        enum { BOUND_SIZE = 0x34 };
        const gptr bound = GSmodelGetBound(model);
        u8 was[BOUND_SIZE];
        memcpy(was, G(bound), BOUND_SIZE);
        skipped = 0;
        seen_only = 1;
        GSmodelRecalculateBound(model);
        seen_only = 0;
        if (!skipped) memcpy(G(bound), was, BOUND_SIZE);
        else colo_log("menu model: %d see-through meshes left out of its box\n", skipped);
    }
    return __real__menuPokemonModelSetupView(obj);
}
