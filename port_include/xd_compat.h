/* Port, Pokémon XD: force-included into every game unit after colo_compat.h (tools/cflags.py). XD is compiled
 * with __MWERKS__ defined, as the console's compiler saw it: what CodeWarrior gave that clang does not is here. */
#ifndef XD_COMPAT_H
#define XD_COMPAT_H
typedef unsigned int uint;
/* CodeWarrior's asm on a declaration (`asm void PSMTXConcat(...)`): the definitions are C here (tools/xd_prep.py) */
#define asm
#define __alloca __builtin_alloca
#ifdef __cplusplus
extern "C" {
#endif
float __frsqrtes(float x);
#ifdef __cplusplus
}
#endif
#endif
