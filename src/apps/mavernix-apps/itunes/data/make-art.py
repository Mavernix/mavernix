#!/usr/bin/env python3
"""iTunes 9's own pictures (the iTunes on the Mac OS X 10.6 DVD) for iTunes'
Snow Leopard design, from the decoded iTunes.rsrc:

    python3 make-art.py ../../../apple-art

writes art/ and art.qrc. Each sheet is as Apple drew it: five states side by
side (disabled, normal, pressed, then disabled and normal in a window that
is not in front); play's sheet has rows for play, pause and stop.
"""
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE / "art"

PICTURES = {
    "transport-back": 316,
    "transport-forward": 318,
    "transport-play": 320,
}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    rsrc = Path(sys.argv[1]) / "snow-leopard-png/Applications/iTunes.app/Contents/Resources/iTunes.rsrc"
    if not rsrc.is_dir():
        sys.exit(f"make-art: {rsrc} is missing (tools/apple-art/decode.py makes it)")
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir()
    for ours, number in PICTURES.items():
        shutil.copy(rsrc / f"{number}.png", OUT / f"{ours}.png")
    names = sorted(p.name for p in OUT.iterdir())
    lines = ['<RCC>', '    <qresource prefix="/itunes-art">']
    lines += [f'        <file alias="{n}">art/{n}</file>' for n in names]
    lines += ['    </qresource>', '</RCC>', '']
    (HERE / "art.qrc").write_text("\n".join(lines))
    print(f"{len(names)} pictures in {OUT}")


main()
