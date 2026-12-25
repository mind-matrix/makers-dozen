"""Writes prompts and the word pieces `text_encoder.WordPieces` finds in them, for the generator's tests.

    python -m motion_model.prompt_cases --out tools/MotionModel/test/data/prompts.json
"""

import argparse
import json
import pathlib
import sys

from motion_model.text_encoder import FIRST, LAST, PADDING, UNKNOWN, WordPieces, split_words

PROMPTS = (
    "a person walks forward",
    "A person walks FORWARD, then turns left.",
    "someone runs backwards slowly and stops",
    "Run!",
    "wave with the right hand; wave with the left hand",
    "a person sits down... and stands up?!",
    "the man's knees bend",
    "half-kneeling, then a push-up",
    "jump 2 times over 1.5 metres",
    "walks at 80% speed (tired)",
    "\"stop\" and 'go'",
    "tabs\tand\nlines\r\nand    spaces",
    "  spaces around  ",
    "caf\u00e9 waiter carries a tray",
    "cafe\u0301 waiter carries a tray",
    "\u00c9L\u00c8VE \u00c0 L'\u00c9COLE",
    "na\u00efve co\u00f6peration",
    "\u00dcbung macht den Meister",
    "Stra\u00dfe und STRA\u1e9eE",
    "\u0130stanbul'da y\u00fcr\u00fcyor",
    "\u015awie\u017cy \u0142\u00f3d\u017a \u0141\u00d3D\u0179",
    "\u0110i b\u1ed9 ch\u1eadm r\u00e3i",
    "\u039f \u039f\u03b4\u03c5\u03c3\u03c3\u03ad\u03b1\u03c2 \u03c4\u03c1\u03ad\u03c7\u03b5\u03b9",
    "\u039f\u0394\u039f\u03a3 \u039f\u0394\u039f\u03a3. \u03a3 \u0391\u03a3\u0391 \u0391\u0301\u03a3\u0301 \u0391'\u03a3'\u0391",
    "\u0427\u0435\u043b\u043e\u0432\u0435\u043a \u0438\u0434\u0451\u0442 \u0412\u041f\u0415\u0420\u0401\u0414",
    "\u05d0\u05d9\u05e9 \u05d4\u05d5\u05b9\u05dc\u05b5\u05da\u05b0",
    "\u0631\u064e\u062c\u064f\u0644 \u064a\u0645\u0634\u064a\u060c \u0628\u0628\u0637\u0621",
    "\u090f\u0915 \u0935\u094d\u092f\u0915\u094d\u0924\u093f \u091a\u0932\u0924\u093e \u0939\u0948\u0964",
    "\u4e00\u4e2a\u4eba\u5411\u524d\u8d70\uff0c\u7136\u540e\u5750\u4e0b\u3002",
    "\u4eba\u304c\u8d70\u3063\u3066\u3001\u624b\u3092\u632f\u308b",
    "\u30ac\u30ae\u30b0\u30b2\u30b4 \u30ab\u3099",
    "\uc0ac\ub78c\uc774 \uac77\ub294\ub2e4",
    "walks\u4eberuns",
    "\ud55c\uae00walks",
    "zero\u200bwidth and soft\u00adhyphen",
    "no\u00a0break\u2003wide\u3000spaces",
    "a \u0007bell and \u0000 nothing \ufffd here",
    "jumps \U0001f600 for joy \U0001f468\u200d\U0001f469\u200d\U0001f467",
    "\u201cquotes\u201d \u2013 dashes \u2014 and\u2026 dots",
    "$5 + 3 = 8 ^ ~ ` | < >",
    "\u20ac5 \u00a35 \u00b15\u00b0",
    "\ufb01st and \ufb02ip",
    "x\u00b2 and \u00bd turn",
    "\u2460 \u2161 \u24d0 \u212b \u2126",
    "\u0390 \u01c5 \u01c4 \u1fb3 \u1f88",
    "\U0001d49c \U00010400 \U0002f800",
    "supercalifragilistic",
    "a" * 100,
    "a" * 101,
    "walk " * 61 + "stops",
    "walk " * 62 + "stops now",
    "a person walks " + "forward " * 58 + "zigzagging then stops",
)
WORDS = (
    "a person walks walk ##s run ##ing forward backwards slowly then turns left right wave with the hand sits down stands up"
    " stops and jump over times half kneel ##ling cafe waiter zero ##width quotes"
)


def word_list():
    """A word list with a few whole words and every character of the prompts but two."""
    letters = sorted({character for prompt in PROMPTS for word in split_words(prompt) for character in word} - set("\u00b1q"))
    marks = (PADDING, UNKNOWN, FIRST, LAST)
    return [*marks, *WORDS.split(), *(x for x in letters if x != "a"), *(f"##{x}" for x in letters if x != "s")]


def cases():
    """The word list, and each prompt with the numbers of its pieces."""
    words = WordPieces(word_list())
    prompts = [{"prompt": prompt, "pieces": words.encode(prompt)} for prompt in PROMPTS]
    return {"formatVersion": 1, "words": words.pieces, "prompts": prompts}


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=pathlib.Path, required=True)
    options = parser.parse_args(arguments)
    options.out.write_text(json.dumps(cases()) + "\n", encoding="ascii")
    return 0


if __name__ == "__main__":
    sys.exit(main())
