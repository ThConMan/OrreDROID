The Dolphin SDK's THP decoders (THPDec.c, THPAudio.c) from the Super Mario Sunshine
decomp with sms-pc-port's host patches (decomp-patches/thp-0*.patch: portable C for the
PowerPC asm Huffman decoder and IDCT, a big-endian audio header read). tools/link.py
compiles them as host code with their symbols renamed sms_THP*; host/thp.c wraps them.
