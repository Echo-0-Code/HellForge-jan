"""Tests for held_mods.py: python -m unittest discover -s scripts/lint/tests"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import held_mods  # noqa: E402

MODULE = """
typedef struct Row { int id; HfMod* mod; } Row; /* HfMod* in a comment */
typedef struct Table { Row rows[4]; } Table;
static Row g_rows[8];
static Table* g_table;
static HfMod g_own = {.id = "hellforge.own"};
static int g_count;
static void Drop(const HfMod* mod) { for (int i = 0; i < g_count; i++) if (g_rows[i].mod == mod) g_rows[i].mod = NULL; }
static void RowsForget(const HfMod* mod) { Drop(mod); }
"""
FEATURES = 'static const Feature kFeatures[] = {{"rows", .forget = RowsForget}};'


def problems(module=MODULE, features=FEATURES, kept=None):
    return held_mods.problems({'rows.c': module, 'features.c': features}, kept or {})


class HeldMods(unittest.TestCase):
    def test_a_kept_mod_needs_a_forget_step(self):
        self.assertEqual(problems(), ['g_table keeps a mod, and no forget step in features.c lets it go'])
        self.assertEqual(len(problems(features='')), 2)

    def test_a_reason_covers_it(self):
        self.assertEqual(problems(kept={'g_table': 'why'}), [])

    def test_a_reason_nothing_needs_is_reported(self):
        self.assertEqual(problems(kept={'g_table': 'why', 'g_rows': 'why'}), ['g_rows is in KEPT but needs no reason now: take it out'])

    def test_the_loader(self):
        self.assertEqual(held_mods.main([]), 0)


if __name__ == '__main__':
    unittest.main()
