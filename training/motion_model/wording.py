"""Says one movement in several ways: as a sentence, a command, a list of tags, in a few words and in detail.

A movement is a list of clauses, each starting with its verb in the plain form: `["walk forward", "turn left"]`.
"""

DOUBLED = frozenset(
    "bob chat chop clap cut drag get hit hop hug jog lap nod pat put run shrug sit skip slip spin step stop strut "
    "swim tap".split()
)
"""The verbs that double their last letter before `ing`."""
IRREGULAR = {"be": ("is", "being"), "have": ("has", "having"), "lie": ("lies", "lying"), "do": ("does", "doing")}
SUBJECTS = ("a person", "someone", "a figure")
SMALL_WORDS = frozenset("a an the and as if their his her its both to of with on in at while".split())


def third_person(verb):
    """`walks` for `walk`."""
    if verb in IRREGULAR:
        return IRREGULAR[verb][0]
    if verb.endswith(("s", "x", "z", "ch", "sh", "o")):
        return verb + "es"
    if verb.endswith("y") and verb[-2] not in "aeiou":
        return verb[:-1] + "ies"
    return verb + "s"


def gerund(verb):
    """`walking` for `walk`."""
    if verb in IRREGULAR:
        return IRREGULAR[verb][1]
    if verb.endswith("e") and not verb.endswith("ee"):
        return verb[:-1] + "ing"
    return verb + (verb[-1] if verb in DOUBLED else "") + "ing"


def said(clauses, inflect=lambda verb: verb):
    """`clauses` one after another, each verb put through `inflect`. An `and` at the start of a clause joins it to the
    one before as something done at the same time."""
    text = ""
    for clause in clauses:
        joined = clause.startswith("and ")
        verb, _, rest = clause.removeprefix("and ").partition(" ")
        words = f"{inflect(verb)} {rest}".strip()
        text += words if not text else (f" and {words}" if joined else f", then {words}")
    return text


def tags(clauses):
    """`clauses` as a list of words, without the small ones and none twice."""
    found = []
    for clause in clauses:
        clause = clause.removeprefix("and ")
        words = [word for word in clause.replace(",", "").split() if word not in SMALL_WORDS]
        for word in (words[0], " ".join(words[1:])):
            if word and word not in found:
                found.append(word)
    return ", ".join(found)


def forms(variants, details, draw):
    """The ways to say a movement: first the sentence the others say again, then a command, tags, a few words, a
    detailed form with `details` added, and a sentence about someone else. `variants` holds the movement in one or more
    wordings, each a list of clauses, and `draw(count)` picks a number below `count`."""
    first = variants[0]
    other = variants[draw(len(variants))]
    another = variants[draw(len(variants))]
    base = f"{SUBJECTS[0]} {said(first, third_person)}"
    found = [base, said(other), tags(first), said(another[:1], gerund)]
    if len(another) > 1:
        found[-1] = said(another, gerund)
    if details:
        found.append(f"{base}, {', '.join(details)}")
    found.append(f"{SUBJECTS[1 + draw(len(SUBJECTS) - 1)]} {said(another, third_person)}")
    return list(dict.fromkeys(found))
