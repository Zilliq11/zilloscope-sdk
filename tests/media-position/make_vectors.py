"""Writes vectors.txt from the cases below, the expected values computed here, apart from the C++
(components/zilloscope_mode_media/media_position.h), with Python's datetime and Decimal:

    python3 tests/media-position/make_vectors.py
"""
from datetime import datetime, timedelta, timezone
from decimal import Decimal, InvalidOperation
from pathlib import Path
import re

HERE = Path(__file__).resolve().parent
STEP = 33
PERIOD = 2 ** 32


def seconds_ms(text):
    if text is None or not re.fullmatch(r"\s*[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?\s*", text):
        return -1
    value = Decimal(text.strip())
    if value < 0:
        return -1
    return int((value * 1000).to_integral_value(rounding="ROUND_DOWN"))


def iso_ms(text):
    if text is None:
        return None
    match = re.fullmatch(r"(\d{4})-(\d{2})-(\d{2})(?:[Tt ](\d{2}):(\d{2})(?::(\d{2})(?:\.(\d+))?)?"
                         r"(Z|z|[+-]\d{2}:?\d{2})?)?", text.strip())
    if not match:
        return None
    y, mo, d, h, mi, s, frac, zone = match.groups()
    moment = datetime(int(y), int(mo), int(d), int(h or 0), int(mi or 0), int(s or 0), tzinfo=timezone.utc)
    if zone and zone not in "Zz":
        sign = -1 if zone[0] == "-" else 1
        digits = zone[1:].replace(":", "")
        moment -= sign * timedelta(hours=int(digits[:2]), minutes=int(digits[2:]))
    millis = int((frac or "0")[:3].ljust(3, "0"))
    return int(moment.timestamp()) * 1000 + millis


def position(state, pos, at, duration, epoch_ms):
    ms = seconds_ms(pos)
    if ms < 0:
        return -1
    updated = iso_ms(at)
    if state == "playing" and epoch_ms >= 0 and updated is not None and epoch_ms > updated:
        ms += epoch_ms - updated
    length = seconds_ms(duration)
    if length > 0 and ms > length:
        ms = length
    return ms


def step_epoch(now_ms, year, month, day, hour, minute, second, offset_min):
    wall = int((datetime(year, month, day, hour, minute, second, tzinfo=timezone.utc)
                - timedelta(minutes=offset_min)).timestamp()) * 1000
    step = (now_ms // STEP) % PERIOD
    # every turn of the steps, the one whose start falls in the clock's second
    for turns in range(0, 64):
        ms = (step + turns * PERIOD) * STEP
        if wall - STEP <= ms < wall + 1000:
            return ms
    return wall


def steps_of(epoch_ms):
    """now_ms of the step that starts at or before epoch_ms: (epoch_ms / 33 mod 2^32) x 33."""
    return (epoch_ms // STEP) % PERIOD * STEP


T0 = iso_ms("2026-12-11T14:33:12.250+00:00")  # the position's date in most cases
PLAYING = [
    # state, position, updated at, duration, epoch_ms, what
    ("playing", "62", "2026-12-11T14:33:12.250+00:00", "337", T0 + 4321, "plays: the position advances by the time since its date"),
    ("playing", "62", "2026-12-11T14:33:12.250+00:00", "337", T0, "at its date: the position itself"),
    ("playing", "62", "2026-12-11T14:33:12.250+00:00", "337", T0 - 800, "a clock behind the date: never backwards"),
    ("playing", "330", "2026-12-11T14:33:12.250+00:00", "337", T0 + 20000, "bounded by the duration"),
    ("playing", "8", "2026-12-11T14:19:00+00:00", "332", iso_ms("2026-12-11T14:19:05.330Z"), "an integer position, a date without fraction (the DLNA add-on)"),
    ("playing", "8.33", "2026-12-11T15:19:00.123456+01:00", "332", iso_ms("2026-12-11T14:19:01Z"), "a fraction of a second, a zone, microseconds cut to the millisecond"),
    ("playing", "1834", "2026-12-11T14:00:00+00:00", None, iso_ms("2026-12-11T14:10:00Z"), "a radio: no duration, no bound"),
    ("playing", "1834", "2026-12-11T14:00:00+00:00", "0", iso_ms("2026-12-11T14:10:00Z"), "a duration of 0: none"),
    ("playing", "62", None, "337", T0 + 4321, "no date: the position as it is"),
    ("playing", "62", "yesterday", "337", T0 + 4321, "a date that is not one: the position as it is"),
    ("playing", "62", "2026-12-11T14:33:12.250+00:00", "337", -1, "no clock (-1): the position as it is"),
    ("paused", "62", "2026-12-11T14:33:12.250+00:00", "337", T0 + 4321, "paused: the position as it is"),
    ("buffering", "0", "2026-12-11T14:33:12.250+00:00", "268", T0 + 4321, "buffering: the position as it is"),
    ("paused", "400", "2026-12-11T14:33:12.250+00:00", "337", T0, "paused beyond the duration: bounded too"),
    ("playing", None, "2026-12-11T14:33:12.250+00:00", "337", T0 + 4321, "no position: unknown"),
    ("playing", "unknown", "2026-12-11T14:33:12.250+00:00", "337", T0 + 4321, "a position that is not a number: unknown"),
    ("playing", "-3", "2026-12-11T14:33:12.250+00:00", "337", T0 + 4321, "a negative position: unknown"),
    ("idle", "0", None, None, T0, "idle with a position of 0"),
]
STEPS = [
    # now_ms (the step's time as the controller has it), wall clock (local) and its offset, what
    (steps_of(iso_ms("2026-12-11T14:33:12.250Z")), (2026, 12, 11, 14, 33, 12, 0), "the device: the step's start in the clock's second"),
    (steps_of(iso_ms("2026-12-11T14:33:12.990Z")), (2026, 12, 11, 15, 33, 12, 60), "a local clock one hour east (Paris in winter)"),
    (steps_of(iso_ms("2026-12-11T14:33:13.000Z")), (2026, 12, 11, 14, 33, 13, 0), "a step that starts on the second"),
    (steps_of(iso_ms("2031-06-01T00:00:00.500Z")), (2031, 6, 1, 0, 0, 0, 0), "after the steps wrapped once more (2^32 steps, ~4.5 years)"),
    (33 * 1000, (2026, 11, 26, 8, 0, 0, 0), "a clock that does not agree with the step (a test sets it): the clock's second"),
]


def text(value):
    return "-" if value is None else value.replace(" ", "\\s")


lines = [
    "# The position of a Home Assistant media player (components/zilloscope_mode_media/media_position.h), checked by",
    "# tests/contracts_test.cpp natively and in WebAssembly. Written by make_vectors.py, which computes the expected",
    "# values apart from the C++ (Python's datetime and Decimal); edit the cases there, not here.",
    "#",
    "#   position <state> <media_position> <media_position_updated_at> <media_duration> <epoch ms> <expected ms>",
    "#            \"-\": absent; expected -1: unknown",
    "#   step <now_ms> <year> <month> <day> <hour> <minute> <second> <utc offset min> <expected epoch ms>",
    "#            step_epoch_ms: the step's time since the Unix epoch, from now_ms (wrapping) and the wall clock",
    "",
]
for state, pos, at, duration, epoch_ms, what in PLAYING:
    lines.append(f"# {what}")
    lines.append(f"position {state} {text(pos)} {text(at)} {text(duration)} {epoch_ms} "
                 f"{position(state, pos, at, duration, epoch_ms)}")
lines.append("")
for now_ms, clock, what in STEPS:
    lines.append(f"# {what}")
    lines.append(f"step {now_ms} {' '.join(str(v) for v in clock)} {step_epoch(now_ms, *clock)}")
(HERE / "vectors.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
print(f"vectors.txt: {len(PLAYING)} positions, {len(STEPS)} steps")
