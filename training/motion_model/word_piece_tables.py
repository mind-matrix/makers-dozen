"""Writes the tables with which the generator reads prompts as `text_encoder.split_words` does, from Python's copy of the
Unicode character database.

    python -m motion_model.word_piece_tables --out tools/MotionModel/src/WordPieceTables.inc
"""

import argparse
import pathlib
import sys
import unicodedata

from motion_model.text_encoder import _is_punctuation

LAST_CODE = 0x10FFFF
HANGUL = range(0xAC00, 0xD7A4)
SURROGATES = range(0xD800, 0xE000)
WIDTH = 120


def _codes():
    return (code for code in range(LAST_CODE + 1) if code not in SURROGATES)


def ranges_where(holds):
    """The first and last code of every run of characters for which `holds` is true."""
    runs = []
    for code in _codes():
        if holds(chr(code)):
            if runs and runs[-1][1] == code - 1:
                runs[-1][1] = code
            else:
                runs.append([code, code])
    return runs


def plain(character):
    """`character` in lower case, taken apart and without accents."""
    return "".join(c for c in unicodedata.normalize("NFD", character.lower()) if unicodedata.category(c) != "Mn")


def plain_forms():
    """The characters that `plain` changes to something else than nothing, with what it makes of them."""
    changed = ((code, plain(chr(code))) for code in _codes() if code not in HANGUL)
    return [(code, text) for code, text in changed if text and text != chr(code)]


def _is_ignorable(character):
    """Whether a capital sigma sees through `character` when it looks for the letters around it."""
    return ("A" + character + "\u03a3").lower()[-1] == "\u03c2" and (character + "\u03a3").lower()[-1] != "\u03c2"


def _wrapped(items):
    lines, line = [], "   "
    for item in items:
        if len(line) + len(item) + 2 > WIDTH:
            lines.append(line)
            line = "   "
        line += f" {item},"
    return "\n".join([*lines, line])


def table_text():
    """The text of the C++ file with the tables."""
    parts = [f"// Written by training/motion_model/word_piece_tables.py from Unicode {unicodedata.unidata_version}."]

    def add_ranges(name, comment, holds):
        runs = ranges_where(holds)
        rows = _wrapped(f"{{{first:#x}, {last:#x}}}" for first, last in runs)
        parts.append(f"/// {comment}\nconstexpr std::array<CodeRange, {len(runs)}> {name} = {{{{\n{rows}\n}}}};")

    category = unicodedata.category
    add_ranges("SPACES", "Characters that part words.", lambda c: c in "\t\n\r" or category(c) in ("Zs", "Zl", "Zp"))
    add_ranges("REMOVED", "Characters that are left out.", lambda c: category(c)[0] == "C" and c not in "\t\n\r" or c == "\ufffd")
    add_ranges("PUNCTUATION", "Characters that are words of their own.", _is_punctuation)
    add_ranges("ACCENTS", "Marks on other characters, which are left out.", lambda c: category(c) == "Mn")
    add_ranges("CASED", "Letters that are capital or small.", lambda c: (c + "\u03a3").lower()[-1] == "\u03c2")
    add_ranges("IGNORABLE", "Characters a capital sigma sees through.", _is_ignorable)
    forms, pool = [], ""
    for code, text in plain_forms():
        place = pool.find(text)
        if place < 0:
            place, pool = len(pool), pool + text
        forms.append(f"{{{code:#x}, {place}, {len(text)}}}")
    rows = _wrapped(forms)
    comment = "Characters that have a small letter or parts, and where those are in PLAIN_CODES."
    parts.append(f"/// {comment}\nconstexpr std::array<PlainForm, {len(forms)}> PLAIN_FORMS = {{{{\n{rows}\n}}}};")
    codes = _wrapped(f"{ord(character):#x}" for character in pool)
    parts.append(f"constexpr std::array<char32_t, {len(pool)}> PLAIN_CODES = {{{{\n{codes}\n}}}};")
    return "\n\n".join(parts) + "\n"


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    options = parser.parse_args(arguments)
    options.out.write_text(table_text(), encoding="ascii")
    return 0


if __name__ == "__main__":
    sys.exit(main())
