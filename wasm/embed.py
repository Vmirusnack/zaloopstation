#!/usr/bin/env python3
"""Puts wasm/cosmix.wasm (base64) and wasm/cxw.js into app/www/index.html between the CXW markers."""
import base64, pathlib, re, sys
root = pathlib.Path(__file__).resolve().parent
html = root.parent / 'app' / 'www' / 'index.html'
b64 = base64.b64encode((root / 'cosmix.wasm').read_bytes()).decode()
js = (root / 'cxw.js').read_text(encoding='utf-8').replace('__B64__', b64)
s = html.read_text(encoding='utf-8')
block = '/*CXW_BEGIN*/\n' + js + '\n/*CXW_END*/'
if '/*CXW_BEGIN*/' in s:
    a = s.index('/*CXW_BEGIN*/'); b = s.index('/*CXW_END*/') + len('/*CXW_END*/')
    s = s[:a] + block + s[b:]
else:
    marker = 'function lsVoice(t,p,when,vel){'
    assert s.count(marker) == 1
    s = s.replace(marker, block + '\n' + marker)
html.write_text(s, encoding='utf-8')
print('embedded', len(b64), 'base64 chars')
