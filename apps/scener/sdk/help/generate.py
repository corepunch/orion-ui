#!/usr/bin/env python3
"""Writes OUT/reference.md from the headers of the SDK: every /** comment, with the declaration under it.

    python3 generate.py OUT
"""
import re, sys
from pathlib import Path

HEADERS = Path(__file__).resolve().parent.parent / 'include/scener'
ORDER = ('plugin', 'model', 'mesh', 'schema', 'panel', 'generator', 'exporter')


def declaration(text):
    """Up to the ; or the body that ends it. A macro is its first line, without what it stands for."""
    if text.startswith('#define'):
        return re.match(r'#define (\w+(\([^)]*\))?)', text)[1]
    depth = 0
    for i, c in enumerate(text):
        depth += (c == '{') - (c == '}')
        if c == ';' and not depth:
            return text[:i + 1]
        if c == '{' and depth == 1 and re.match(r'static inline', text):
            return text[:i].strip() + ';'
    raise SystemExit(f'no declaration after a comment: {text[:80]!r}')


def name(code):
    return (re.search(r'}\s*(\w+);$', code) or re.search(r'\*?(\w+)\s*\(', code) or re.match(r'(?:struct )?(\w+)', code))[1]


def page(header):
    out, text = [], header.read_text()
    for comment in re.finditer(r'/\*\* (.*?)\s*\*/\n?', text, re.S):
        words = re.sub(r'\n \*(?: |$|(?=\n))', '\n', comment[1]).strip()
        if words.startswith('# '):
            title, _, rest = words.partition('\n')
            out.append(f'#{title}\n\n`#include <scener/{header.name}>`\n\n{rest}'.rstrip())
        else:
            code = declaration(text[comment.end():])
            out.append(f'### {name(code)}\n\n{words}\n\n```c\n{code}\n```')
    return out


parts = ['# Scener SDK reference\n\nMade from the headers in `sdk/include/scener` by `make scener-docs`. Do not edit.']
assert {h.stem for h in HEADERS.glob('*.h')} == set(ORDER), 'list every header in ORDER'
for stem in ORDER:
    parts += page(HEADERS / f'{stem}.h')
Path(sys.argv[1], 'reference.md').write_text('\n\n'.join(parts) + '\n')
