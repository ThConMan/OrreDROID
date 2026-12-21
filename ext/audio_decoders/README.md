# Audio decoders

For `host/musicdecode.c`, the player's own music (`host/music.c`): single-file decoders, each public domain (or MIT-0 / MIT, at
your choice; the licences are at the end of each file). Only `host/musicdecode.c` builds them.

- `dr_mp3.h` v0.6.39, `dr_flac.h` v0.12.42 and `dr_wav.h` v0.13.16 from [mackron/dr_libs](https://github.com/mackron/dr_libs)
  (commit da35f9d), by David Reid: MP3, FLAC and WAV
- Ogg Vorbis is `ext/stb/stb_vorbis.c`.
