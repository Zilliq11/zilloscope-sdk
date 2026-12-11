"""From the aircraft the coordinator read to a reading of the flights contract (contract.py): positions relative to
the home, moved to the reading's time, the tracked aircraft chosen with hysteresis. Standard library only, nothing of
Home Assistant: the coordinator keeps the state (the tracked aircraft's address) and passes it back each time.
"""
from __future__ import annotations

import math
from dataclasses import dataclass
from typing import Any

from .contract import MAX_AIRCRAFT, Aircraft, Reading

EARTH_RADIUS_M = 6371008.8
KNOT_M_S = 1852 / 3600
# How far an aircraft is moved to the reading's time, at most: a position older than this stays where it was seen.
MAX_POSITION_AGE_S = 60
# The tracked aircraft is kept until another is clearly closer: closer by this many km, and by this ratio.
TRACK_MARGIN_KM = 1.0
TRACK_RATIO = 0.8
# The window ("facing" option): the aircraft within this angle of its direction are tracked first.
FACING_HALF_ANGLE = 60
FACING_DIRECTIONS = {"none": None, "n": 0, "ne": 45, "e": 90, "se": 135, "s": 180, "sw": 225, "w": 270, "nw": 315}
EMERGENCY_SQUAWKS = {"7500", "7600", "7700"}
UNKNOWN_TEXTS = {"", "unknown", "none"}


def relative_m(home: tuple[float, float], lat: float, lon: float) -> tuple[float, float]:
    """East and north of the home in metres: a local flat projection, exact to a few metres over 100 km."""
    lat0, lon0 = home
    dlon = (lon - lon0 + 540) % 360 - 180
    east = math.radians(dlon) * math.cos(math.radians((lat + lat0) / 2)) * EARTH_RADIUS_M
    north = math.radians(lat - lat0) * EARTH_RADIUS_M
    return east, north


def _number(value: Any) -> float | None:
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
        return None
    return float(value)


def _text(value: Any) -> str:
    text = str(value).strip() if value is not None else ""
    return "" if text.lower() in UNKNOWN_TEXTS else text


def _airport(plane: dict[str, Any], prefix: str) -> str:
    """The IATA code of the route's airport, else its ICAO code."""
    return _text(plane.get(f"{prefix}_iata")) or _text(plane.get(f"{prefix}_icao"))


def _clamp(value: float, low: int, high: int) -> int:
    return max(low, min(high, int(round(value))))


def to_contract(plane: dict[str, Any], home: tuple[float, float]) -> Aircraft | None:
    """An aircraft of the coordinator (_process_aircraft's dict) for the contract, moved along its track for the age
    of its position (seen_pos, at most MAX_POSITION_AGE_S); None without a position or an address."""
    lat, lon = _number(plane.get("latitude")), _number(plane.get("longitude"))
    hex_code = _text(plane.get("hex")).lower()
    body = hex_code[1:] if hex_code.startswith("~") else hex_code
    if lat is None or lon is None or len(body) != 6 or any(c not in "0123456789abcdef" for c in body):
        return None
    east, north = relative_m(home, lat, lon)
    track, speed = _number(plane.get("heading")), _number(plane.get("speed_kts"))
    age = _number(plane.get("seen_pos"))
    if track is not None and speed is not None and age is not None and age > 0:
        flown = speed * KNOT_M_S * min(age, MAX_POSITION_AGE_S)
        east += flown * math.sin(math.radians(track))
        north += flown * math.cos(math.radians(track))
    altitude = plane.get("altitude_ft")
    ground = isinstance(altitude, str) and altitude.strip().lower() == "ground"
    altitude_ft = _number(altitude)
    vertical = _number(plane.get("vertical_rate_fpm"))
    emergency = _text(plane.get("squawk")) in EMERGENCY_SQUAWKS or bool(_text(plane.get("emergency")))
    return Aircraft(
        hex=hex_code,
        east_hm=_clamp(east / 100, -10000, 10000),
        north_hm=_clamp(north / 100, -10000, 10000),
        track=None if track is None else int(round(track)) % 360,
        speed_kt=None if speed is None else _clamp(speed, 0, 2000),
        altitude_ft=None if ground or altitude_ft is None else _clamp(altitude_ft, -2000, 99999),
        ground=ground,
        vertical_fpm=None if vertical is None else _clamp(vertical, -20000, 20000),
        callsign=_text(plane.get("flight")),
        registration=_text(plane.get("tail")),
        type=_text(plane.get("aircraft_type")),
        operator=_text(plane.get("operator")),
        origin=_airport(plane, "origin"),
        destination=_airport(plane, "destination"),
        category=_text(plane.get("category")),
        emergency=emergency,
        military=bool(plane.get("military")),
    )


def _distance_hm2(a: Aircraft) -> int:
    return a.east_hm ** 2 + a.north_hm ** 2


def _bearing(a: Aircraft) -> float:
    return math.degrees(math.atan2(a.east_hm, a.north_hm)) % 360


def _angle(a: float, b: float) -> float:
    return abs((a - b + 180) % 360 - 180)


def choose_tracked(aircraft: list[Aircraft], previous: str | None, facing: str | None = None) -> str | None:
    """The address of the tracked aircraft: the closest, airborne first, within the window first (the facing
    direction, FACING_HALF_ANGLE either side); the previous one kept until another is clearly closer (TRACK_MARGIN_KM
    and TRACK_RATIO). None without aircraft."""
    pool = [a for a in aircraft if not a.ground] or list(aircraft)
    direction = FACING_DIRECTIONS.get(facing or "none")
    if direction is not None:
        pool = [a for a in pool if _angle(_bearing(a), direction) <= FACING_HALF_ANGLE] or pool
    if not pool:
        return None
    best = min(pool, key=lambda a: (_distance_hm2(a), a.hex))
    current = next((a for a in pool if a.hex == previous), None)
    if current is None or current is best:
        return best.hex
    best_km = math.sqrt(_distance_hm2(best)) / 10
    current_km = math.sqrt(_distance_hm2(current)) / 10
    clearly_closer = best_km <= current_km - TRACK_MARGIN_KM and best_km <= current_km * TRACK_RATIO
    return best.hex if clearly_closer else current.hex


@dataclass
class Built:
    reading: Reading
    tracked: str | None


def build_reading(planes: list[dict[str, Any]], home: tuple[float, float], time_ms: int, radius_km: float,
                  previous_tracked: str | None = None, facing: str | None = None) -> Built:
    """A reading of the contract from the coordinator's aircraft: the MAX_AIRCRAFT closest (the order the writer
    keeps), the tracked one chosen among them."""
    aircraft = [a for a in (to_contract(plane, home) for plane in planes) if a is not None]
    seen: set[str] = set()
    unique = []
    for a in sorted(aircraft, key=lambda a: (_distance_hm2(a), a.hex)):
        if a.hex not in seen:
            seen.add(a.hex)
            unique.append(a)
    kept = unique[:MAX_AIRCRAFT]
    tracked = choose_tracked(kept, previous_tracked, facing)
    index = next((i for i, a in enumerate(kept) if a.hex == tracked), None)
    reading = Reading(time_ms=int(time_ms), radius_km=_clamp(radius_km, 1, 500), state="ok", tracked=index,
                      aircraft=kept)
    return Built(reading, tracked)
