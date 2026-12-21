#!/usr/bin/env python3
"""On the PC: the Pokemon models Orre Launcher made here from your own Battle Revolution disc and 3DS ROM, in one zip for the
phone (OrreiOS: Settings, Later generations, Pokemon models). The launcher's folder is only read.
    python3 tools/models_zip.py "OrreiOS Models.zip" [the launcher's data folder] [kept/pictures-VERSION.bin]
The last is the pictures worked out from them (ios/launcher/kept.js), which the phone's launcher leaves in its data folder after
a game (tools/launcher_pc.sh): with it, the phone's first game with every generation on starts in seconds, not minutes."""
import os, sys, zipfile
from pathlib import Path

out = Path(sys.argv[1])
data = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(os.environ['APPDATA']) / 'colosseum-launcher'
count = 0
part = out.with_name(out.name + '.part')
with zipfile.ZipFile(part, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as pack:
    for folder in ('battle-revolution/models', 'usum-models/models', 'usum-models/item-icons'):
        for file in sorted((data / folder).rglob('*')):
            if file.is_file():
                pack.write(file, file.relative_to(data).as_posix())
                count += file.name == 'model.pkx'
    if len(sys.argv) > 3: pack.write(sys.argv[3], 'kept/' + Path(sys.argv[3]).name)
if not count:
    part.unlink()
    sys.exit('No models are made here yet: make them in Orre Launcher, under Settings, Later generations, Pokemon models.')
os.replace(part, out)
print(f'{out}: {count} models, {out.stat().st_size / 1e6:.0f} MB')
