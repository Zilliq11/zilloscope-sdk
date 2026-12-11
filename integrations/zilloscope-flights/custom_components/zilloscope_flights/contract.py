"""The flights contract, version 1: the text this integration publishes for the Zilloscope displays' flights mode.
The format and what the display computes from it are described in the core's
components/zilloscope_mode_flights/flights_contract.h; this module writes the text, and reads it and computes as the
display does (integer arithmetic, the same table of sines), for the shared vectors (tests/flights/vectors.txt of the
repository, written by tests/flights/make_vectors.py). Standard library only, nothing of Home Assistant.
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field

VERSION = 1
MAX_AIRCRAFT = 16
MAX_TEXT = 2048
STALE_MS = 150000
MAX_MOVE_MS = STALE_MS
STATES = ("ok", "error", "limit", "off")
TEXT_LIMITS = {"callsign": 8, "registration": 10, "type": 4, "operator": 24, "origin": 4, "destination": 4,
               "category": 2}

# sin(d degrees) x 16384, rounded, d = 0..90 (the core's flights_contract.cpp has the same table).
SIN_Q14 = (
    0, 286, 572, 857, 1143, 1428, 1713, 1997, 2280, 2563, 2845, 3126, 3406, 3686, 3964, 4240,
    4516, 4790, 5063, 5334, 5604, 5872, 6138, 6402, 6664, 6924, 7182, 7438, 7692, 7943, 8192, 8438,
    8682, 8923, 9162, 9397, 9630, 9860, 10087, 10311, 10531, 10749, 10963, 11174, 11381, 11585, 11786, 11982,
    12176, 12365, 12551, 12733, 12911, 13085, 13255, 13421, 13583, 13741, 13894, 14044, 14189, 14330, 14466, 14598,
    14726, 14849, 14968, 15082, 15191, 15296, 15396, 15491, 15582, 15668, 15749, 15826, 15897, 15964, 16026, 16083,
    16135, 16182, 16225, 16262, 16294, 16322, 16344, 16362, 16374, 16382, 16384,
)


@dataclass
class Aircraft:
    """An aircraft of a reading: its position relative to the home in hectometres; None for what is not known."""

    hex: str
    east_hm: int
    north_hm: int
    track: int | None = None
    speed_kt: int | None = None
    altitude_ft: int | None = None
    ground: bool = False
    vertical_fpm: int | None = None
    callsign: str = ""
    registration: str = ""
    type: str = ""
    operator: str = ""
    origin: str = ""
    destination: str = ""
    category: str = ""
    emergency: bool = False
    military: bool = False


@dataclass
class Reading:
    time_ms: int
    radius_km: int
    state: str = "ok"
    resume_ms: int | None = None
    tracked: int | None = None
    aircraft: list[Aircraft] = field(default_factory=list)


# ======================= writing =======================

def clean(text: str, limit: int) -> str:
    """A text field: no separator nor line break (each becomes a space), trimmed, cut at `limit` bytes of UTF-8
    (never inside a character)."""
    text = "".join(" " if c in ",;\r\n" else c for c in (text or "")).strip()
    data = text.encode("utf-8")[:limit]
    return data.decode("utf-8", errors="ignore")


def _optional(value) -> str:
    return "" if value is None else str(int(value))


def write(reading: Reading) -> str:
    """The text of a reading: its aircraft in the order of their distance, then of their address, the 16 closest;
    the tracked index follows its aircraft."""
    if reading.state not in STATES:
        raise ValueError(f"unknown state: {reading.state}")
    order = sorted(range(len(reading.aircraft)),
                   key=lambda i: (reading.aircraft[i].east_hm ** 2 + reading.aircraft[i].north_hm ** 2,
                                  reading.aircraft[i].hex))[:MAX_AIRCRAFT]
    tracked = order.index(reading.tracked) if reading.tracked is not None and reading.tracked in order else None
    lines = [";".join(["v1", str(int(reading.time_ms)), str(int(reading.radius_km)), reading.state,
                       _optional(reading.resume_ms if reading.state == "limit" else None), _optional(tracked)])]
    for i in order:
        a = reading.aircraft[i]
        altitude = "G" if a.ground else _optional(a.altitude_ft)
        flags = ("E" if a.emergency else "") + ("M" if a.military else "")
        lines.append(",".join([
            a.hex.lower(), str(int(a.east_hm)), str(int(a.north_hm)), _optional(a.track), _optional(a.speed_kt),
            altitude, _optional(a.vertical_fpm), clean(a.callsign, 8), clean(a.registration, 10), clean(a.type, 4),
            clean(a.operator, 24), clean(a.origin, 4), clean(a.destination, 4), clean(a.category, 2), flags]))
    return "\n".join(lines)


# ======================= reading, as the display does =======================

class Refused(ValueError):
    """A text that is not one of the contract; its argument says why (empty, size, version, header, state)."""


def _int(text: str) -> int | None:
    body = text[1:] if text.startswith("-") else text
    if not body or len(body) > 15 or not all("0" <= c <= "9" for c in body):
        return None
    return int(text)


def _optional_in(text: str, low: int, high: int):
    """(ok, value): empty is (True, None)."""
    if text == "":
        return True, None
    value = _int(text)
    return (value is not None and low <= value <= high), value


def _is_hex(text: str) -> bool:
    body = text[1:] if text.startswith("~") else text
    return len(body) == 6 and all(c in "0123456789abcdef" for c in body)


def _cut(text: str, limit: int) -> str:
    """The display cuts at `limit` bytes, even inside a character: done on the bytes, as it does."""
    data = text.encode("utf-8", errors="surrogateescape")
    return data[:limit].decode("utf-8", errors="surrogateescape") if len(data) > limit else text


def _aircraft(line: str) -> Aircraft | None:
    f = line.split(",")
    if len(f) < 15 or not _is_hex(f[0]):
        return None
    east, north = _int(f[1]), _int(f[2])
    ok_track, track = _optional_in(f[3], 0, 359)
    ok_speed, speed = _optional_in(f[4], 0, 2000)
    ok_vertical, vertical = _optional_in(f[6], -20000, 20000)
    if east is None or not -10000 <= east <= 10000 or north is None or not -10000 <= north <= 10000 \
            or not (ok_track and ok_speed and ok_vertical):
        return None
    ground, altitude = f[5] == "G", None
    if not ground and f[5] != "":
        altitude = _int(f[5])
        if altitude is None or not -2000 <= altitude <= 99999:
            return None
    return Aircraft(hex=f[0], east_hm=east, north_hm=north, track=track, speed_kt=speed, altitude_ft=altitude,
                    ground=ground, vertical_fpm=vertical, callsign=_cut(f[7], 8), registration=_cut(f[8], 10),
                    type=_cut(f[9], 4), operator=_cut(f[10], 24), origin=_cut(f[11], 4),
                    destination=_cut(f[12], 4), category=_cut(f[13], 2), emergency="E" in f[14],
                    military="M" in f[14])


def parse(text: str) -> Reading:
    """Reads a text of the contract as the display does; raises Refused when it is not one."""
    if not text:
        raise Refused("empty")
    if len(text.encode("utf-8", errors="surrogateescape")) > MAX_TEXT:
        raise Refused("size")
    lines = [line[:-1] if line.endswith("\r") else line for line in text.split("\n")]
    head = lines[0].split(";")
    if head[0] != "v1":
        raise Refused("version" if len(head[0]) > 1 and head[0][0] == "v" else "header")
    if len(head) < 6:
        raise Refused("header")
    time_ms, radius = _int(head[1]), _int(head[2])
    ok_resume, resume = _optional_in(head[4], 0, 2 ** 62 - 1)
    ok_tracked, tracked = _optional_in(head[5], 0, 1000)
    if time_ms is None or time_ms < 0 or radius is None or not 1 <= radius <= 500 or not ok_resume \
            or not ok_tracked:
        raise Refused("header")
    if head[3] not in STATES:
        raise Refused("state")
    reading = Reading(time_ms=time_ms, radius_km=radius, state=head[3], resume_ms=resume)
    written = 0
    for line in lines[1:]:
        if line == "":
            continue
        aircraft = _aircraft(line) if len(reading.aircraft) < MAX_AIRCRAFT else None
        if aircraft is not None:
            if written == tracked:
                reading.tracked = len(reading.aircraft)
            reading.aircraft.append(aircraft)
        written += 1
    return reading


# ======================= what the display computes =======================

def div_round(a: int, b: int) -> int:
    """a / b to the nearest, halves away from zero; b > 0 (C++'s division truncates: no // here)."""
    return (a + b // 2) // b if a >= 0 else -((-a + b // 2) // b)


def sin_q14(degrees: int) -> int:
    d = degrees % 360
    if d <= 90:
        return SIN_Q14[d]
    if d <= 180:
        return SIN_Q14[180 - d]
    if d <= 270:
        return -SIN_Q14[d - 180]
    return -SIN_Q14[360 - d]


def cos_q14(degrees: int) -> int:
    return sin_q14(degrees + 90)


def position_at(a: Aircraft, time_ms: int, epoch_ms: int) -> tuple[int, int]:
    """(east, north) in metres at epoch_ms: moved along the track for the time since the measurement."""
    east, north = a.east_hm * 100, a.north_hm * 100
    if a.track is None or a.speed_kt is None:
        return east, north
    dt = min(max(epoch_ms - time_ms, 0), MAX_MOVE_MS)
    flown_mm = div_round(a.speed_kt * 1852 * dt, 3600)
    return (east + div_round(flown_mm * sin_q14(a.track), 16384 * 1000),
            north + div_round(flown_mm * cos_q14(a.track), 16384 * 1000))


def blend(start: tuple[int, int], end: tuple[int, int], since_ms: int, blend_ms: int) -> tuple[int, int]:
    if blend_ms <= 0 or since_ms >= blend_ms:
        return end
    since = max(since_ms, 0)
    return (start[0] + div_round((end[0] - start[0]) * since, blend_ms),
            start[1] + div_round((end[1] - start[1]) * since, blend_ms))


def distance_m(position: tuple[int, int]) -> int:
    return math.isqrt(position[0] ** 2 + position[1] ** 2)


def compass8(position: tuple[int, int]) -> int:
    east, north = position
    e, n = abs(east), abs(north)
    if e * 10000 <= n * 4142:
        return 0 if north >= 0 else 4
    if n * 10000 <= e * 4142:
        return 2 if east >= 0 else 6
    if east >= 0:
        return 1 if north >= 0 else 3
    return 7 if north >= 0 else 5


def heading8(track: int) -> int:
    return ((track % 360) * 2 + 45) // 90 % 8


def approach(a: Aircraft, position: tuple[int, int]):
    """(time to the closest approach in ms, how close in m, where along its path in m), or None without a track or a
    speed."""
    if a.track is None or a.speed_kt is None or a.speed_kt <= 0:
        return None
    ve = div_round(a.speed_kt * 1852000 * sin_q14(a.track), 3600 * 16384)
    vn = div_round(a.speed_kt * 1852000 * cos_q14(a.track), 3600 * 16384)
    vv = ve * ve + vn * vn
    if vv == 0:
        return None
    pe, pn = position[0] * 1000, position[1] * 1000
    t = div_round(-(pe * ve + pn * vn) * 1000, vv)
    t = min(max(t, -1000000000), 1000000000)
    ce, cn = pe + div_round(ve * t, 1000), pn + div_round(vn * t, 1000)
    return t, div_round(math.isqrt(ce * ce + cn * cn), 1000), div_round(-t * math.isqrt(vv), 1000000)
