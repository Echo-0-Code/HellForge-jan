#!/usr/bin/env python3
"""Every place in the mod loader that keeps a mod must let it go when the mod is taken out.

A kept mod is a file-level variable that holds an HfMod pointer, itself or in its rows. It is let go when a function
reached from a forget, stop or leave step of features.c (or from CodeRemove) names it. The rest need a line in KEPT that
says why. Run by CI's structure lint job: held_mods.py [<native/mod-loader>]; 0 fine, 1 something is kept and not let go.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

CONTENT = 'content: live_content.c gives its numbers on or leaves them dead'
REGISTRY = "the registry's: a removed mod's stays in memory for what still holds it (docs/modding/live.md)"
KEPT = {
    'g_abilities': CONTENT, 'g_attachments': CONTENT, 'g_behaviours': CONTENT, 'g_boosters': CONTENT,
    'g_damages': CONTENT, 'g_patterns': CONTENT, 'g_stratagems': CONTENT, 'g_addedBeams': CONTENT, 'g_addedArcs': CONTENT,
    'g_beams': CONTENT, 'g_arcs': CONTENT,
    'g_apiTexts': REGISTRY, 'g_networkTypes': REGISTRY, 'g_unitCopies': REGISTRY, 'g_namedPlacements': REGISTRY,
    'g_stratagemCategories': REGISTRY, 'g_vanillaPlacements': REGISTRY,
    'g_heldLaunches': "a launch under way: given back as its missile goes (abilities.c)",
    'g_spends': 'CurrencyTick tells no mod that is gone',
    'g_queue': 'an event under way: it goes to listeners, and the mod has none left',
    'g_crHits': 'crashes found in this update, told in the same one',
    'g_liveSetup': 'the live set-up under way', 'g_liveMod': "the editor's own", 'g_lcBack': 'the live set-up under way',
    'g_statsProbes': 'read-back checks for the log',
    'g_luaCodes': "the Lua bridge's, which a session keeps",
    'g_spLists': 'packages by stratagem, read by a detour without the lock: a list stays for the session',
    'g_wpList': 'packages by weapon, read by a detour without the lock: a row stays for the session',
    'g_wpQueue': 'picks for the next game update; the mod is only named in the log',
    'g_writesLost': 'asked by CodeRemovable: a mod named there is not taken out',
}

ROW_STEP = re.compile(r'\.(?:forget|stop|leave)\s*=\s*(\w+)')
STRUCT = re.compile(r'\bstruct\s*(\w*)\s*\{')
FUNCTION = re.compile(r'^(?:static\s+)?[\w\s*]*?\b(\w+)\([^;{}]*\)\s*\{', re.M)
VARIABLE = re.compile(r'^static\s+(?:(?:const|volatile|struct)\s+)*(\w+)\s*(\*?)((?:[^;={(]|\{\s*0?\s*\})*)(?==|;)', re.M)
QUALIFIERS = r'(?:const\s+|volatile\s+)*'


def without_comments(text: str) -> str:
    """The C text with its comments blanked and its strings emptied."""
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"',
                  lambda m: re.sub(r'[^\n]', ' ', m[0]) if m[0][0] == '/' else '""', text, flags=re.S)


def block_end(text: str, at: int) -> int:
    """Where the block whose `{` ends at `at` closes."""
    depth = 1
    while depth and at < len(text):
        depth += (text[at] == '{') - (text[at] == '}')
        at += 1
    return at


def holding_types(texts: list[str]) -> set[str]:
    """The struct types with an HfMod pointer in them, directly or through another such struct."""
    bodies = {}
    for text in texts:
        for m in STRUCT.finditer(text):
            end = block_end(text, m.end())
            named = re.match(r'\s*(\w+)\s*;', text[end:])
            for name in {m[1], named[1] if named else ''} - {''}:
                bodies[name] = text[m.end():end - 1]
    held = {n for n, b in bodies.items() if re.search(r'\bHfMod\s*\*\s*' + QUALIFIERS + r'\w+\s*[\[,;]', b)}
    while more := {n for n, b in bodies.items() if n not in held
                   and any(re.search(rf'\b{h}\s*\*?\s*\w+\s*[\[,;]', b) for h in held)}:
        held |= more
    return held - {'HfMod'} # the loader's own mods are objects, not kept ones


def kept_variables(texts: list[str]) -> set[str]:
    """The file-level variables that hold a mod. An HfMod of the loader's own (no pointer) is not one."""
    types, found = holding_types(texts), set()
    for text in texts:
        for m in VARIABLE.finditer(text):
            if m[1] in types or (m[1] == 'HfMod' and m[2]):
                found |= {name for name in re.findall(r'(?:^|,)\s*\**\s*' + QUALIFIERS + r'(\w+)', m[3])}
    return found


def let_go(texts: list[str], features: str) -> str:
    """The code reached when a mod is taken out."""
    bodies: dict[str, str] = {}
    for text in texts:
        for m in FUNCTION.finditer(text):
            bodies[m[1]] = bodies.get(m[1], '') + text[m.end():block_end(text, m.end())]
    todo, seen = ['CodeRemove', *ROW_STEP.findall(features)], set()
    while todo:
        name = todo.pop()
        if name in bodies and name not in seen:
            seen.add(name)
            todo += re.findall(r'\b[A-Za-z_]\w+\b', bodies[name])
    return ' '.join(bodies[name] for name in sorted(seen))


def problems(files: dict[str, str], kept: dict[str, str]) -> list[str]:
    """What to fix, by file text. Empty when every kept mod is let go or has its reason."""
    texts = [without_comments(t) for t in files.values()]
    reached = set(re.findall(r'\w+', let_go(texts, without_comments(files['features.c']))))
    variables = kept_variables(texts)
    lost = variables - reached
    return ([f'{v} keeps a mod, and no forget step in features.c lets it go' for v in sorted(lost - set(kept))]
            + [f'{v} is in KEPT but needs no reason now: take it out' for v in sorted(set(kept) - lost)])


def main(arguments: list[str]) -> int:
    folder = Path(arguments[0]) if arguments else Path(__file__).resolve().parents[2] / 'native' / 'mod-loader'
    found = problems({p.name: p.read_text(encoding='utf-8') for p in sorted(folder.glob('*.[ch]'))}, KEPT)
    print('\n'.join(f'held mods: {line}' for line in found) or 'held mods: every kept mod is let go')
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
