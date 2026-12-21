/* HSD class helpers that robj.c and initialize.c call by these names but no linked unit
 * defines (hsdObjIsDescendantOf, hsdForgetClassLibrary): taken from the decomp's
 * hsd_class.c. Linked last, so only symbols nothing else defines come from here. */
#include "src/hsd/hsd_class.c"
