void fn_800E0C78(void);
void GSmathInitCosTable(void);
/* the GQR setup is for paired-single loads, which the port does not use */
void GSmathInit(void) { fn_800E0C78(); GSmathInitCosTable(); }
