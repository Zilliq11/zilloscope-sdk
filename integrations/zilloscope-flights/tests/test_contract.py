"""Tests for the flights contract the integration writes (contract.py), against the repository's shared vectors
(tests/flights/vectors.txt, also read by the core's C++ natively and in WebAssembly)."""

import importlib.util
import re
import sys
from pathlib import Path

import pytest

from custom_components.zilloscope_flights import contract
from custom_components.zilloscope_flights.contract import Aircraft, Reading

ROOT = Path(__file__).resolve().parents[3]
VECTORS = ROOT / "tests" / "flights" / "vectors.txt"
MAKER = ROOT / "tests" / "flights" / "make_vectors.py"

needs_repository = pytest.mark.skipif(not VECTORS.exists(), reason="outside the zilloscope-sdk repository")


def unescape(text: str) -> bytes:
    """\\s a space, \\xHH a byte, \\| a bar, \\\\ a backslash (tests/contracts_test.cpp's unescape)."""
    out = bytearray()
    i = 0
    while i < len(text):
        c = text[i]
        if c == "\\" and i + 1 < len(text):
            n = text[i + 1]
            if n == "x":
                out.append(int(text[i + 2:i + 4], 16))
                i += 4
                continue
            out += b" " if n == "s" else n.encode()
            i += 2
            continue
        out += c.encode()
        i += 1
    return bytes(out)


def fields(line: str) -> list[str]:
    """The fields of a vector line, split on the bars that are not escaped, trimmed."""
    return [part.strip() for part in re.split(r"(?<!\\)\|", line)]


def maker():
    spec = importlib.util.spec_from_file_location("flights_make_vectors", MAKER)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


@needs_repository
def test_vectors_are_what_the_writer_makes() -> None:
    """The shared file is what make_vectors.py writes from this contract.py: edited cases are regenerated."""
    assert maker().vectors() == VECTORS.read_text(encoding="utf-8")


@needs_repository
def test_reader_and_arithmetic_on_the_shared_vectors() -> None:
    """Every vector, computed by this integration's contract.py as the display computes it."""
    dump, field = maker().dump, maker().field
    count = 0
    for line in VECTORS.read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        kind, given, expected = fields(line)
        words = given.split()
        number = lambda word: None if word == "-" else int(word)  # noqa: E731
        if kind == "parse":
            try:
                got = dump(contract.parse(unescape(given).decode("utf-8", errors="surrogateescape")))
            except contract.Refused as refused:
                got = f"refused {refused.args[0]}"
        elif kind == "move":
            a = Aircraft("39856f", int(words[0]), int(words[1]), number(words[2]), number(words[3]))
            got = " ".join(map(str, contract.position_at(a, int(words[4]), int(words[5]))))
        elif kind == "blend":
            v = list(map(int, words))
            got = " ".join(map(str, contract.blend((v[0], v[1]), (v[2], v[3]), v[4], v[5])))
        elif kind == "approach":
            a = Aircraft("39856f", 0, 0, number(words[2]), number(words[3]))
            result = contract.approach(a, (int(words[0]), int(words[1])))
            got = "unknown" if result is None else " ".join(map(str, result))
        elif kind == "distance":
            got = str(contract.distance_m((int(words[0]), int(words[1]))))
        elif kind == "compass":
            got = str(contract.compass8((int(words[0]), int(words[1]))))
        elif kind == "heading":
            got = str(contract.heading8(int(words[0])))
        elif kind == "sin":
            got = f"{contract.sin_q14(int(words[0]))} {contract.cos_q14(int(words[0]))}"
        else:
            raise AssertionError(f"unknown line: {line}")
        assert got == expected, line
        count += 1
    assert count > 90
    assert field("") == "-"


def test_sine_table() -> None:
    """The table written out is the rounded sine; the C++ has the same values."""
    import math

    assert len(contract.SIN_Q14) == 91
    assert all(contract.SIN_Q14[d] == round(math.sin(math.radians(d)) * 16384) for d in range(91))


def test_round_trip() -> None:
    """What the writer writes, the reader reads back, the tracked aircraft following its line."""
    aircraft = [
        Aircraft("39856f", -123, 456, 271, 450, 35000, False, -64, "AFR1234", "F-GKXA", "A320", "Air France", "CDG",
                 "LIS", "A3"),
        Aircraft("3a51c2", 25, 3, None, None, None, True, None, "", "F-GHRT", "DR40", "", "", "", "A1"),
    ]
    text = contract.write(Reading(1765467000000, 40, "ok", tracked=0, aircraft=aircraft))
    back = contract.parse(text)
    assert [a.hex for a in back.aircraft] == ["3a51c2", "39856f"]
    assert back.tracked == 1
    assert back.aircraft[1] == aircraft[0]
    assert back.aircraft[0] == aircraft[1]


def test_writer_keeps_the_text_under_its_size() -> None:
    """16 aircraft with every field at its longest stay under MAX_TEXT; more are cut to the 16 closest."""
    longest = [
        Aircraft(f"~{i:06x}", -10000, -10000 + i, 359, 2000, -2000, False, -20000, "W" * 20, "W" * 20, "W" * 20,
                 "W" * 40, "W" * 20, "W" * 20, "W" * 20, emergency=True, military=True)
        for i in range(40)
    ]
    text = contract.write(Reading(9999999999999, 500, "limit", resume_ms=9999999999999, tracked=3,
                                  aircraft=longest))
    assert len(text.encode("utf-8")) <= contract.MAX_TEXT
    assert len(contract.parse(text).aircraft) == contract.MAX_AIRCRAFT


def test_writer_cleans_the_texts() -> None:
    """Separators and line breaks become spaces; a text is cut between characters."""
    assert contract.clean("A,B;C\nD", 24) == "A B C D"
    assert contract.clean("  Société  ", 5) == "Soci"
    assert contract.clean(None, 8) == ""


def test_writer_refuses_an_unknown_state() -> None:
    with pytest.raises(ValueError):
        contract.write(Reading(0, 40, "paused"))


def test_refusals() -> None:
    for text, why in [("", "empty"), ("v2;0;40;ok;;", "version"), ("v1;0;40", "header"), ("v1;0;40;nope;;", "state"),
                      ("v1;0;40;ok;;\n" + "x" * 3000, "size")]:
        with pytest.raises(contract.Refused) as refused:
            contract.parse(text)
        assert refused.value.args[0] == why


if __name__ == "__main__":
    sys.exit(pytest.main([__file__]))
