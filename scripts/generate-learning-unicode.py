#!/usr/bin/env python3
"""Regenerate the scalar Unicode classification table used by AndroidLearningEligibility.h."""
import pathlib
import unicodedata as u
out = [f'// Generated from Python Unicode {u.unidata_version} general categories; 1=letter, 2=number/punctuation/symbol, 3=whitespace.']
start = previous = 0
for cp in range(0x110001):
    c = chr(cp) if cp < 0x110000 else ''
    kind = 0 if not c else 3 if c.isspace() else 1 if u.category(c).startswith('L') else 2 if u.category(c)[0] in 'NPS' else 0
    if kind != previous:
        if previous:
            out.append(f'{{0x{start:x},0x{cp-1:x},{previous}}},')
        start, previous = cp, kind
(pathlib.Path(__file__).resolve().parent.parent / 'AndroidLearningUnicode.inc').write_text('\n'.join(out) + '\n', encoding='utf-8')
