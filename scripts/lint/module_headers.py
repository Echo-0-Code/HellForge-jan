#!/usr/bin/env python3
"""The mod loader's module headers say all that other files use of a module.

A header that starts with "Interface of a.c, b.c." stands for those files. Another loader file may use a function or a
file-level variable of theirs only when a header declares it, and none may declare such a function again for itself. An
HfApi call (Api...) is known through api_init.h and needs no header there. Run by CI's structure lint job:
module_headers.py [<native/mod-loader>]; 0 fine, 1 something is missing.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

from held_mods import without_comments

INTERFACE = re.compile(r'Interface of ([\w., ]+?\.c)\.')
STATEMENT = re.compile(r'^static\b[^;{}=]*(?=[;{=])', re.M)
NAME = re.compile(r'\b(\w+)\s*\(')
VARIABLE = re.compile(r'(\w+)\s*(?:\[[^\]]*\]\s*)*(?=,|$)')


def names(statement: str) -> tuple[set[str], set[str]]:
    """The functions and the variables a file-level static statement names."""
    flat, last = re.sub(r'\(\s*(?:\w+\s+)*\*\s*(\w+)\s*(\[[^\]]*\])?\)\s*\([^()]*\)', r' \1', statement), None
    functions = {NAME.search(flat)[1]} if NAME.search(flat) else set()
    while last != flat: # parameters away, innermost first
        last, flat = flat, re.sub(r'\([^()]*\)', '@', flat)
    functions |= set(re.findall(r'\b(\w+)\s*@', flat))
    return functions, set() if '@' in flat else {m[1] for m in VARIABLE.finditer(flat.strip())}


def statics(text: str) -> tuple[set[str], set[str], set[str]]:
    """A file's defined functions, its variables, and the functions it only declares."""
    defined, variables, declared = set(), set(), set()
    for m in STATEMENT.finditer(text):
        functions, values = names(m[0])
        variables |= values
        (defined if text[m.end()] == '{' else declared).update(functions)
    return defined, variables, declared


def problems(files: dict[str, str]) -> list[str]:
    """What to fix, by file text. Empty when the headers say it all."""
    code = {name: without_comments(text) for name, text in files.items()}
    words = {name: set(re.findall(r'\w+', text)) for name, text in code.items()}
    parts = {name: statics(text) for name, text in code.items()}
    headers = {name: INTERFACE.search(text)[1].replace(' ', '').split(',') for name, text in files.items()
               if name.endswith('.h') and INTERFACE.search(text)}
    shown = {n for h in headers for group in parts[h] for n in group}
    found = []
    for header, modules in headers.items():
        for module in modules:
            if module not in code:
                found.append(f'{header} stands for {module}, which is not there')
                continue
            defined, variables, _ = parts[module]
            others = [n for n in code if n not in modules and n not in headers]
            for name in sorted((defined | variables) - shown):
                users = [n for n in others if name in words[n] and not (n == 'api_init.h' and name.startswith('Api'))]
                if users:
                    found.append(f'{name} of {module} is used by {users[0]}, and {header} does not declare it')
    every = {n for defined, _, _ in parts.values() for n in defined}
    for header in headers:
        found += [f'{header} declares {name}, which no file defines' for name in sorted(parts[header][2] - every)]
    for name in code:
        again = parts[name][2] & {n for h in headers for n in parts[h][2]} if name not in headers else set()
        found += [f'{name} declares {n} again: a module header does already' for n in sorted(again)]
    return found


def main(arguments: list[str]) -> int:
    folder = Path(arguments[0]) if arguments else Path(__file__).resolve().parents[2] / 'native' / 'mod-loader'
    found = problems({p.name: p.read_text(encoding='utf-8') for p in sorted(folder.glob('*.[ch]'))})
    print('\n'.join(f'module headers: {line}' for line in found) or 'module headers: they say all that other files use')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
