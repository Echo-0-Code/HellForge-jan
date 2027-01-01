"""Tests for module_headers.py: python -m unittest discover -s scripts/lint/tests"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import module_headers  # noqa: E402

HEADER = """/* Interface of rows.c, more.c. Rows. */
typedef int (*RowFn)(int row);
static int RowAdd(int (*fn)(int row), int at); /* RowHidden */
static RowFn g_rowFn;
"""
ROWS = """
static int g_rows[8], g_count;
static int RowHidden(int at) { return g_rows[at]; }
static int RowAdd(int (*fn)(int row),
    int at)
{
    return fn(RowHidden(at));
}
static int ApiRows(void) { return g_count; }
"""


def problems(user, header=HEADER):
    return module_headers.problems({'rows.h': header, 'rows.c': ROWS, 'more.c': '', 'api_init.h': 'ApiRows', 'user.c': user})


class ModuleHeaders(unittest.TestCase):
    def test_what_the_header_declares_may_be_used(self):
        self.assertEqual(problems('int Use(void) { return RowAdd(g_rowFn, 1); /* RowHidden */ }'), [])

    def test_the_rest_may_not(self):
        self.assertEqual(problems('int Use(void) { return RowHidden(1) + g_rows[2]; }'),
                         ['RowHidden of rows.c is used by user.c, and rows.h does not declare it',
                          'g_rows of rows.c is used by user.c, and rows.h does not declare it'])

    def test_no_second_declaration(self):
        self.assertEqual(problems('static int RowAdd(int (*fn)(int row), int at); /* rows.c */'),
                         ['user.c declares RowAdd again: a module header does already'])

    def test_a_header_declares_only_what_there_is(self):
        self.assertEqual(problems('', HEADER + 'static void RowGone(void);'), ['rows.h declares RowGone, which no file defines'])

    def test_the_loader(self):
        self.assertEqual(module_headers.main([]), 0)


if __name__ == '__main__':
    unittest.main()
