#!/bin/sh
# Screenshots for docs/HOW-TO-PLAY.md, rendered by the real UI code on the
# host: docs/screens/<name>.png at 2x (480x480), for the ones the docs show. The
# rest stay in build/ to look at. Needs gcc and Python's Pillow.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build docs/screens; rm -f build/doc_*.rgba
gcc -O1 -o build/doc_screens host/doc_screens.c engine/vs_engine.c ui/vs_ui.c ui/vs_gfx.c -lm
./build/doc_screens
python3 - <<'PY'
import glob, os
docs = open('docs/HOW-TO-PLAY.md').read() + open('README.md').read()
from PIL import Image
for f in sorted(glob.glob('build/doc_*.rgba')):
    name = os.path.basename(f)[4:-5]
    im = Image.frombytes('RGBA', (240, 240), open(f, 'rb').read()).convert('RGB')
    im.resize((480, 480), Image.NEAREST).save(out := f'docs/screens/{name}.png' if f'screens/{name}.png' in docs else f'build/doc_{name}.png')
    print(out)
PY
