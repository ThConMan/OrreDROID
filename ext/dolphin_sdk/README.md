The parts of the GameCube SDK the host code builds against: the headers `ext/sms_gx`,
`ext/sms_thp` and `host` include, and the GD command-list sources `ext/sms_gx` compiles.

Copied from the Super Mario Sunshine decomp (chasem-dev/sms-english, a fork of doldecomp/sms) at
967436b8c623834d38a57d34923775f45eca8861: `libs/dolphin/include` to `include`,
`libs/dolphin/src/gd` to `src/gd`, and `include/macros.h` to `include`. Only the files the build
reads are here; add others from there as they're needed. CC0 (LICENSE).
