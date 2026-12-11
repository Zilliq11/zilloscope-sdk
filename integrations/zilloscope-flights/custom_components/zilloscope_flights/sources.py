"""The sources of aircraft, several at once: where each is asked (the home's position rounded to about 1 km), how often
it may be (its limits), which one is asked at each update and what happens when one fails or refuses, and the
merging of their answers by ICAO address. Standard library only, nothing of Home Assistant: the coordinator does
the requests and keeps a Scheduler.

At each update, a local receiver (no limit, nothing leaves the home) is read every time; the online sources take
turns, the one read longest ago first among those allowed, the next one in the same update when it fails. A failing
source is set aside for 30 s, doubled at each failure up to 15 minutes; one that answers 429 until its Retry-After
(10 minutes without one).
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field
from email.utils import parsedate_to_datetime
from typing import Any

from .const import (
    ADSB_FI_API_HOST,
    ADSB_FI_API_PATH_TEMPLATE,
    ADSB_FI_API_SCHEME,
    ADSB_LOL_API_HOST,
    ADSB_LOL_API_PATH_TEMPLATE,
    ADSB_LOL_API_SCHEME,
    ADSBEXCHANGE_API_HOST,
    ADSBEXCHANGE_API_PATH_TEMPLATE,
    ADSBEXCHANGE_API_SCHEME,
    AIRPLANES_LIVE_API_HOST,
    AIRPLANES_LIVE_API_PATH_TEMPLATE,
    AIRPLANES_LIVE_API_SCHEME,
    NM_TO_KM,
    SOURCE_TYPE_ADSB_FI,
    SOURCE_TYPE_ADSB_LOL,
    SOURCE_TYPE_ADSBEXCHANGE,
    SOURCE_TYPE_AIRPLANES_LIVE,
    SOURCE_TYPE_LOCAL,
)


@dataclass(frozen=True)
class Online:
    """An online source: its address, and the least time between two requests its limits allow."""

    scheme: str
    host: str
    path: str
    min_interval_s: float
    name: str


ONLINE = {
    # 1 request per second, no daily quota; errors count in the limit. Personal, non-commercial use; credit adsb.fi.
    SOURCE_TYPE_ADSB_FI: Online(ADSB_FI_API_SCHEME, ADSB_FI_API_HOST, ADSB_FI_API_PATH_TEMPLATE, 1, "adsb.fi"),
    # Without a key, 500 requests a day per address (a fixed 24 h window): one every 3 minutes at most. ODbL data.
    SOURCE_TYPE_ADSB_LOL: Online(ADSB_LOL_API_SCHEME, ADSB_LOL_API_HOST, ADSB_LOL_API_PATH_TEMPLATE, 180,
                                 "adsb.lol"),
    # Asks for a key since late 2026; 1 request per second.
    SOURCE_TYPE_AIRPLANES_LIVE: Online(AIRPLANES_LIVE_API_SCHEME, AIRPLANES_LIVE_API_HOST,
                                       AIRPLANES_LIVE_API_PATH_TEMPLATE, 1, "airplanes.live"),
    # A paid key: its plan's limit, told by its 429.
    SOURCE_TYPE_ADSBEXCHANGE: Online(ADSBEXCHANGE_API_SCHEME, ADSBEXCHANGE_API_HOST, ADSBEXCHANGE_API_PATH_TEMPLATE,
                                     0, "ADS-B Exchange"),
}
# The online sources that need nothing (no key): offered as additional sources.
KEYLESS = (SOURCE_TYPE_ADSB_FI, SOURCE_TYPE_ADSB_LOL)
NAMES = {SOURCE_TYPE_LOCAL: "local receiver", **{key: online.name for key, online in ONLINE.items()}}

FAILURE_BACKOFF_S = 30
FAILURE_BACKOFF_MAX_S = 900
LIMIT_BACKOFF_S = 600
# The home's position in the requests: rounded to 0.01° (at most 0.56 km north-south, less east-west); the radius
# asked is widened by this much so that no aircraft of the perimeter is missed, and the answers are filtered again
# against the exact position.
ROUND_DECIMALS = 2
ROUND_MARGIN_KM = 1.0


def request_point(home: tuple[float, float], radius_km: float) -> tuple[float, float, int]:
    """The position and radius (whole nautical miles) an online source is asked for."""
    lat, lon = (round(value, ROUND_DECIMALS) for value in home)
    return lat + 0.0, lon + 0.0, max(1, math.ceil((radius_km + ROUND_MARGIN_KM) / NM_TO_KM))


def online_url(source: str, home: tuple[float, float], radius_km: float) -> str:
    online = ONLINE[source]
    lat, lon, dist = request_point(home, radius_km)
    return f"{online.scheme}://{online.host}{online.path.format(lat=f'{lat:.2f}', lon=f'{lon:.2f}', dist=dist)}"


def retry_after_s(value: str | None, now_s: float) -> float | None:
    """A Retry-After header in seconds from now: a number of seconds, or an HTTP date; None when there is none."""
    if not value:
        return None
    value = value.strip()
    if value.isdigit():
        return float(value)
    try:
        return max(0.0, parsedate_to_datetime(value).timestamp() - now_s)
    except (TypeError, ValueError, IndexError, OverflowError):
        return None


class Malformed(ValueError):
    """An answer that is not a list of aircraft (an error page, a changed format)."""


def answer_planes(data: Any, now_s: float) -> tuple[list[dict[str, Any]], float]:
    """The aircraft of a source's answer (readsb's format: `ac` online, `aircraft` from a receiver) and its time in
    seconds (`now`, in seconds or milliseconds; `now_s` without it). Raises Malformed."""
    if not isinstance(data, dict):
        raise Malformed("not an object")
    planes = data.get("ac", data.get("aircraft"))
    if not isinstance(planes, list):
        raise Malformed("no list of aircraft")
    when = data.get("now")
    if isinstance(when, bool) or not isinstance(when, (int, float)) or not math.isfinite(when) or when <= 0:
        when = now_s
    elif when > 1e11:
        when = when / 1000.0
    return [plane for plane in planes if isinstance(plane, dict)], float(when)


def merge(answers: list[tuple[list[dict[str, Any]], float]]) -> tuple[list[dict[str, Any]], float]:
    """The aircraft of several answers, one per ICAO address: the freshest position wins. Their `seen_pos` counted from
    the newest answer's time, which is returned."""
    if not answers:
        return [], 0.0
    reference = max(when for _, when in answers)
    best: dict[str, tuple[float, dict[str, Any]]] = {}
    order: list[str] = []
    for planes, when in answers:
        for plane in planes:
            key = str(plane.get("hex", "")).strip().lower()
            if not key:
                continue
            seen = plane.get("seen_pos", plane.get("seen", 0))
            seen = seen if isinstance(seen, (int, float)) and not isinstance(seen, bool) else 0
            position_time = when - float(seen)
            if key not in best:
                order.append(key)
            if key not in best or position_time > best[key][0]:
                best[key] = (position_time, plane)
    merged = []
    for key in order:
        position_time, plane = best[key]
        plane = dict(plane)
        plane["seen_pos"] = round(reference - position_time, 3)
        merged.append(plane)
    return merged, reference


@dataclass
class Health:
    """What the scheduler knows of a source."""

    next_ms: int = 0  # not before: its rate limit
    blocked_until_ms: int = 0  # set aside after a failure or a 429
    failures: int = 0
    limited: bool = False  # set aside by a 429
    last_ms: int = -1  # the last request
    requests: int = 0
    errors: int = 0


@dataclass
class Scheduler:
    """Which source to ask at each update."""

    sources: list[str]
    health: dict[str, Health] = field(default_factory=dict)

    def __post_init__(self) -> None:
        for source in self.sources:
            self.health.setdefault(source, Health())

    def _min_interval_ms(self, source: str) -> int:
        online = ONLINE.get(source)
        return int(online.min_interval_s * 1000) if online else 0

    def available(self, source: str, now_ms: int) -> bool:
        h = self.health[source]
        return now_ms >= h.next_ms and now_ms >= h.blocked_until_ms

    def plan(self, now_ms: int) -> tuple[list[str], list[str]]:
        """(the sources read every time: a local receiver; the online ones in the order to try them: available, the
        one read longest ago first)."""
        local = [s for s in self.sources if s == SOURCE_TYPE_LOCAL and self.available(s, now_ms)]
        online = [s for s in self.sources if s != SOURCE_TYPE_LOCAL and self.available(s, now_ms)]
        online.sort(key=lambda s: (self.health[s].last_ms, self.sources.index(s)))
        return local, online

    def succeeded(self, source: str, now_ms: int) -> None:
        h = self.health[source]
        h.failures, h.limited, h.last_ms, h.blocked_until_ms = 0, False, now_ms, 0
        h.next_ms = now_ms + self._min_interval_ms(source)
        h.requests += 1

    def failed(self, source: str, now_ms: int) -> None:
        h = self.health[source]
        h.failures += 1
        h.limited, h.last_ms = False, now_ms
        h.blocked_until_ms = now_ms + min(FAILURE_BACKOFF_S * 2 ** (h.failures - 1), FAILURE_BACKOFF_MAX_S) * 1000
        h.next_ms = now_ms + self._min_interval_ms(source)
        h.requests += 1
        h.errors += 1

    def refused(self, source: str, now_ms: int, retry_s: float | None) -> None:
        """A 429: set aside until it accepts again."""
        h = self.health[source]
        h.limited, h.last_ms = True, now_ms
        h.blocked_until_ms = now_ms + int((LIMIT_BACKOFF_S if retry_s is None else retry_s) * 1000)
        h.requests += 1
        h.errors += 1

    def limited_until_ms(self, now_ms: int) -> int | None:
        """When every source refuses (429): the time the first accepts again; else None."""
        blocked = [self.health[s] for s in self.sources]
        if not blocked or not all(h.limited and h.blocked_until_ms > now_ms for h in blocked):
            return None
        return min(h.blocked_until_ms for h in blocked)

    def summary(self, now_ms: int) -> dict[str, Any]:
        """Each source's state, for an entity's attributes."""
        out = {}
        for source in self.sources:
            h = self.health[source]
            state = "ok"
            if h.blocked_until_ms > now_ms:
                state = "limited" if h.limited else "failing"
            out[NAMES.get(source, source)] = {"state": state, "requests": h.requests, "errors": h.errors}
        return out
