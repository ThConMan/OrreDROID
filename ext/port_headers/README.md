Headers that let GameCube SDK code compile as host code: `dolphin/types.h` with fixed-width
types, `port_compat.h`, the SDK's float conversions and so on. `ext/sms_gx`, `ext/sms_thp` and
`host` include them.

Copied from sms-pc-port's `src` (chasem-dev/sms-pc-port) at
40f26ac7ce5addba299ce817f636d0eca677162c. Only the files the build reads are here. MIT (LICENSE).
