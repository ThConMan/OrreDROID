/* The battle state both online games compare at each choice, beside CHECK (host/onlinedigest.c). */
#ifndef COLO_ONLINEDIGEST_H
#define COLO_ONLINEDIGEST_H
#include "colo.h"

enum { DIGEST_TEXT = 2048 };

typedef struct {
    u32 hash;               /* what goes on the wire, as " d=XXXXXXXX" */
    char text[DIGEST_TEXT]; /* the same state to read, for the log */
} ColoDigest;

/* the state of the battle now: both sides' parties, the Pokemon out, the sides' and the field's conditions */
void colo_digest_make(ColoDigest* digest);

/* logs the state, each side on a line of its own, with WHAT (e.g. "act", "irekae") saying where it was taken */
void colo_digest_log(const ColoDigest* digest, const char* what);

/* the digest a line carries (its " d=XXXXXXXX"): 1 with *out set, 0 for a line without one (an older build's) */
int colo_digest_parse(const char* line, u32* out);

#endif
