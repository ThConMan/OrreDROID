# mGBA, for the port's GBA

[mGBA](https://mgba.io) at commit `0b40863f64d0940f333fa1c638e75f86f8a26a33`, by Vicki Pfau and its contributors, under the
Mozilla Public License 2.0 (`LICENSE`). The port builds its GBA core library from it
(`ext/gba_link`); `tools/vendor_mgba.sh` writes this folder again from that commit.

Only the core library's sources are kept: `src/platform` keeps `cmake`, `posix`, `windows` and `test`,
`src/third-party` keeps `inih`, and `res`, `doc`, `cinema` and the frontends are left out. No file
is changed.
