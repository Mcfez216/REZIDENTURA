#!/usr/bin/env python3
"""Builds src/lang.cpp from tools/ru.txt: one "English label=Russian" per line, first wins."""
import os
here = os.path.dirname(os.path.abspath(__file__))
d = {}
for line in open(os.path.join(here, 'ru.txt'), encoding='utf-8'):
    line = line.rstrip('\n')
    if '=' in line and not line.startswith('#'):
        k, v = line.split('=', 1)
        d.setdefault(k, v)
q = lambda s: '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'
out = ['// lang.cpp - the Russian interface: labels, tabs, buttons, headings and the names of things.',
       '// Made by tools/make_lang.py from tools/ru.txt; edit that and run it again. The dossiers stay in English.',
       '#include "game.h"', '#include <unordered_map>', '', 'namespace gs {', '',
       'const Str* russianOf(const Str& en) {',
       '    static const std::unordered_map<Str, Str> RU = {']
out += ['        {%s, %s},' % (q(k), q(v)) for k, v in d.items()]
out += ['    };', '    auto i = RU.find(en);', '    return i == RU.end() ? nullptr : &i->second;', '}', '', '}  // namespace gs', '']
open(os.path.join(here, '..', 'src', 'lang.cpp'), 'w', encoding='utf-8').write('\n'.join(out))
print(len(d), 'labels')
