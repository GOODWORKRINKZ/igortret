"""Embed the standalone offline drawing page; regenerates only when its bytes change."""
import gzip
from pathlib import Path
from SCons.Script import Import

Import('env')
root = Path(env.subst('$PROJECT_DIR'))
page = gzip.compress((root / 'web' / 'frame.html').read_bytes(), compresslevel=9, mtime=0)
generated = Path(env.subst('$BUILD_DIR')) / 'page'
generated.mkdir(parents=True, exist_ok=True)
header = generated / 'FramePageData.h'
lines = [', '.join(str(n) for n in page[i:i + 32]) for i in range(0, len(page), 32)]
code = '#pragma once\nconst uint8_t kFramePage[] PROGMEM = {\n' + ',\n'.join(lines) + '\n};\n'
if not header.is_file() or header.read_text(encoding='ascii') != code:
    header.write_text(code, encoding='ascii')
env.Append(CPPPATH=[str(generated)])
