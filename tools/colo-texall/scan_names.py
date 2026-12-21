#!/usr/bin/env python3
"""Every texture name on the disc (names only, no decoding): scan_names.py ISO OUT.tsv"""
import os
import sys
from multiprocessing import Pool

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import colodisc as cd  # noqa: E402

ISO = sys.argv[1]


def work(item):
    arc, (a, b) = item
    with open(ISO, "rb") as f:
        f.seek(a)
        d = f.read(b)
    rows = []
    for en, typ, data in cd.fsys_entries(d):
        for fmt, w, h, mip, img, pal, tf, kind in cd.textures_in(typ, data):
            for m in (False, True) if mip else (False,):
                rows.append((cd.name(fmt, w, h, img, pal, m), arc, en, typ, fmt, w, h))
    return rows


if __name__ == "__main__":
    items = sorted(((k, v) for k, v in cd.disc_files(ISO).items() if k.endswith(".fsys")), key=lambda kv: -kv[1][1])
    seen = {}
    with Pool(os.cpu_count()) as p:
        for rows in p.imap_unordered(work, items, chunksize=4):
            for r in rows:
                seen.setdefault(r[0], r)
    with open(sys.argv[2], "w") as o:
        for r in sorted(seen.values()):
            o.write("\t".join(map(str, r)) + "\n")
    print(len(seen), "texture names")
