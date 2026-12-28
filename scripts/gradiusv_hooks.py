#!/usr/bin/env python3
"""Puts the Gradius V (USA, SLUS-20712) hooks into the C++ that eerecomp made: gradiusv_hooks.py <generated folder>.

port.sh runs it after every translation. The hooks only call functions of the runtime (runtime/src/system.cpp and gv_*.inc); the
translated code itself stays on the player's own computer. Running it twice changes nothing.
"""
import os
import re
import sys

HEADER = '#include "ps2/system.hpp"'


def after_label(address, line):
    def change(text):
        return re.subn(r'(?m)^(L_%s:.*)$' % address, lambda m: m.group(1) + '\n    ' + line, text, count=1)
    return change


def music(text):
    # the music group's volume, as the per-frame sound update reads it
    old = 'c.f[0] = ld32((c.r[2].w[0] - 13344u));'
    return text.replace(old, 'c.f[0] = ps2::gv_music(ld32((c.r[2].w[0] - 13344u)));'), text.count(old)


def stages(text):
    # Stage Select's look at the saved progress: the furthest loop, stage and area
    total = 0
    for which in range(3):
        text, n = re.subn(r'ld8\(\((c\.r\[[0-9]+\]\.w\[0\]) \+ %du\)\)' % (2852 + which),
                          lambda m, w=which: 'ps2::gv_progress(ld8((%s + %du)), %d)' % (m.group(1), 2852 + w, w), text)
        total += n
    return text, total


HOOKS = [
    # file, the name to look for, how, how many places
    ('unit_0003.cpp', 'lowlag_pad_read', after_label('0010E9D0', 'ps2::lowlag_pad_read(c, 0x0048E890u, 0x00499688u);'), 1),  # the pad is read
    ('unit_0065.cpp', 'gv_music', music, 1),
    ('unit_00B0.cpp', 'gv_progress', stages, 6),
    ('unit_0071.cpp', 'gv_ship', after_label('002C7E00', 'ps2::gv_ship(c);'), 1),  # the ship's update: where its hitbox is
]


def main():
    folder = sys.argv[1]
    for name, word, change, expected in HOOKS:
        path = os.path.join(folder, name)
        with open(path, encoding='utf-8', newline='') as f:
            text = f.read()
        if word in text:
            continue
        text, places = change(text)
        if places != expected:
            sys.exit('gradiusv_hooks: %s: %d places for %s, expected %d' % (name, places, word, expected))
        if HEADER not in text:
            text = text.replace('#include "units.hpp"', '#include "units.hpp"\n' + HEADER, 1)
        with open(path, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
    print('Gradius V: low lag, music, stage select and hitbox hooks are in')


main()
