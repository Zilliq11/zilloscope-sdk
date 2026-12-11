"""Tests for the reading of the flights contract the integration publishes: positions relative to the home, the
tracked aircraft, the coordinator's reading and the Display Feed sensor."""
from __future__ import annotations

import math
from pathlib import Path
from unittest.mock import AsyncMock, patch

import pytest
from homeassistant.helpers.update_coordinator import UpdateFailed
from pytest_homeassistant.common import MockConfigEntry

from custom_components.zilloscope_flights import contract
from custom_components.zilloscope_flights.contract import Aircraft
from custom_components.zilloscope_flights.coordinator import ADSBDataUpdateCoordinator
from custom_components.zilloscope_flights.flights import (
    EARTH_RADIUS_M,
    build_reading,
    choose_tracked,
    relative_m,
    to_contract,
)
from custom_components.zilloscope_flights.sensor import DisplayFeedSensor

VECTORS = Path(__file__).resolve().parents[3] / "tests" / "flights" / "vectors.txt"
# A public place, not anybody's home: the Paris Notre-Dame point zero.
HOME = (48.853, 2.3499)


def place(east_m: float, north_m: float, home=HOME) -> tuple[float, float]:
    """The latitude and longitude of a point east and north of the home (relative_m's inverse)."""
    lat = home[0] + math.degrees(north_m / EARTH_RADIUS_M)
    lon = home[1] + math.degrees(east_m / (EARTH_RADIUS_M * math.cos(math.radians((lat + home[0]) / 2))))
    return lat, lon


def unescape(text: str) -> str:
    out, i = bytearray(), 0
    while i < len(text):
        if text[i] == "\\" and i + 1 < len(text):
            n = text[i + 1]
            if n == "x":
                out.append(int(text[i + 2:i + 4], 16))
                i += 4
                continue
            out += b" " if n == "s" else n.encode()
            i += 2
            continue
        out += text[i].encode()
        i += 1
    return out.decode("utf-8")


def first_vector_text() -> str:
    """The text of the first parse vector of the shared file (an airliner, a glider, a light aircraft)."""
    for line in VECTORS.read_text(encoding="utf-8").splitlines():
        if line.startswith("parse |"):
            return unescape(line.split(" | ")[1])
    raise AssertionError("no parse vector")


def source_response() -> dict:
    """What adsb.lol answers for the first vector's aircraft (its v2 fields), measured at 1765467000000."""
    afr, glider, light = place(-12300, 45600), place(1800, -900), place(2500, 300)
    return {
        "now": 1765467000000,
        "total": 3,
        "ac": [
            {"hex": "39856f", "flight": "AFR1234 ", "r": "F-GKXA", "t": "A320", "lat": afr[0], "lon": afr[1],
             "alt_baro": 35000, "gs": 450.2, "track": 270.6, "baro_rate": -64, "category": "A3", "dst": 25.4},
            {"hex": "dd1f07", "flight": "FCLGS", "r": "F-CLGS", "t": "GLID", "lat": glider[0], "lon": glider[1],
             "alt_baro": 2600, "gs": 45, "track": 95, "baro_rate": 200, "category": "B1", "dst": 1.1},
            {"hex": "3a51c2", "r": "F-GHRT", "t": "DR40", "lat": light[0], "lon": light[1], "alt_baro": "ground",
             "category": "A1", "dst": 1.4},
        ],
    }


def make_coordinator(hass, **options):
    hass.config.latitude, hass.config.longitude = HOME
    entry = MockConfigEntry(
        domain="zilloscope_flights",
        data={"source_type": "adsb_lol", "radius": 50, "update_interval": 10, "enable_routes": True,
              "min_altitude": 0, **options},
    )
    entry.add_to_hass(hass)
    with patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock):
        coordinator = ADSBDataUpdateCoordinator(hass, entry)
    coordinator._operators_db = {"AFR": ["Air France", "France"]}
    coordinator._db_loaded = True
    return coordinator, entry


ROUTES = {"AFR1234": {"origin_icao": "LFPG", "origin_iata": "CDG", "destination_icao": "LPPT",
                      "destination_iata": "LIS", "route_string": "CDG - LIS"}}


async def refresh(coordinator, response=None, error=None) -> None:
    fetch = AsyncMock(side_effect=error) if error else AsyncMock(return_value=response)
    with (
        patch.object(ADSBDataUpdateCoordinator, "_async_fetch_data", fetch),
        patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock),
        patch.object(ADSBDataUpdateCoordinator, "_lookup_routes", AsyncMock(return_value=ROUTES)),
    ):
        await coordinator.async_refresh()


# ======================= positions =======================

def test_relative_position() -> None:
    """A degree of latitude is 111.2 km; east shrinks with the cosine of the latitude; across the antimeridian."""
    east, north = relative_m((48.0, 2.0), 49.0, 2.0)
    assert east == 0 and abs(north - 111195) < 1
    east, north = relative_m((48.0, 2.0), 48.0, 3.0)
    assert abs(east - 111195 * math.cos(math.radians(48))) < 1 and north == 0
    east, _ = relative_m((0.0, 179.9), 0.0, -179.9)
    assert abs(east - 22239) < 1


def test_place_is_the_inverse() -> None:
    lat, lon = place(-12300, 45600)
    east, north = relative_m(HOME, lat, lon)
    assert abs(east + 12300) < 0.01 and abs(north - 45600) < 0.01


def test_to_contract_fields() -> None:
    lat, lon = place(1000, 2000)
    plane = {"hex": "4CA1F0", "latitude": lat, "longitude": lon, "heading": 359.7, "speed_kts": 290.4,
             "altitude_ft": 9000, "vertical_rate_fpm": -1800, "flight": "RYR81FD", "tail": "EI-DWL",
             "aircraft_type": "B738", "operator": "Ryanair", "origin_iata": "Unknown", "origin_icao": "EGSS",
             "destination_iata": "MAD", "category": "A3", "squawk": "7700", "military": True}
    a = to_contract(plane, HOME)
    assert (a.hex, a.east_hm, a.north_hm, a.track, a.speed_kt) == ("4ca1f0", 10, 20, 0, 290)
    assert (a.origin, a.destination, a.emergency, a.military, a.ground) == ("EGSS", "MAD", True, True, False)


def test_to_contract_ground_unknown_and_refused() -> None:
    lat, lon = place(0, 0)
    a = to_contract({"hex": "~abc123", "latitude": lat, "longitude": lon, "altitude_ft": "ground"}, HOME)
    assert a.ground and a.altitude_ft is None and a.track is None and a.speed_kt is None
    assert to_contract({"hex": "abc123"}, HOME) is None
    assert to_contract({"hex": "xyz", "latitude": lat, "longitude": lon}, HOME) is None
    assert to_contract({"hex": "abc123", "latitude": float("nan"), "longitude": lon}, HOME) is None


def test_to_contract_moves_an_old_position() -> None:
    """A position seen 10 s before the reading is moved along the track: 360 kt north is 1 852 m."""
    lat, lon = place(0, 0)
    plane = {"hex": "abc123", "latitude": lat, "longitude": lon, "heading": 0, "speed_kts": 360, "seen_pos": 10}
    assert (to_contract(plane, HOME).east_hm, to_contract(plane, HOME).north_hm) == (0, 19)
    plane["seen_pos"] = 600
    assert to_contract(plane, HOME).north_hm == 111  # at most 60 s


# ======================= the tracked aircraft =======================

def ac(hex_code: str, east_hm: int, north_hm: int, ground: bool = False) -> Aircraft:
    return Aircraft(hex_code, east_hm, north_hm, ground=ground)


def test_tracked_is_the_closest_airborne() -> None:
    assert choose_tracked([ac("aaaaaa", 10, 0, ground=True), ac("bbbbbb", 50, 0), ac("cccccc", 0, 80)], None) \
        == "bbbbbb"
    assert choose_tracked([ac("aaaaaa", 10, 0, ground=True)], None) == "aaaaaa"
    assert choose_tracked([], "aaaaaa") is None


def test_tracked_hysteresis() -> None:
    """Kept until another is closer by 1 km and by 20 %."""
    assert choose_tracked([ac("aaaaaa", 100, 0), ac("bbbbbb", 85, 0)], "aaaaaa") == "aaaaaa"  # 1.5 km, 15 %
    assert choose_tracked([ac("aaaaaa", 100, 0), ac("bbbbbb", 79, 0)], "aaaaaa") == "bbbbbb"  # 2.1 km, 21 %
    assert choose_tracked([ac("aaaaaa", 30, 0), ac("bbbbbb", 21, 0)], "aaaaaa") == "aaaaaa"  # 30 %, 0.9 km
    assert choose_tracked([ac("bbbbbb", 79, 0)], "aaaaaa") == "bbbbbb"  # gone


def test_tracked_window() -> None:
    """Facing east: the closest within 60° of east first, else the closest."""
    planes = [ac("aaaaaa", 0, 20), ac("bbbbbb", 50, 10), ac("cccccc", -10, 0)]
    assert choose_tracked(planes, None, "e") == "bbbbbb"
    assert choose_tracked(planes, None, "none") == "cccccc"
    assert choose_tracked(planes[:1], None, "s") == "aaaaaa"


def test_build_keeps_the_closest_and_tracks_among_them() -> None:
    planes = []
    for i in range(20):
        lat, lon = place(1000 + 500 * i, 0)
        planes.append({"hex": f"4000{i:02x}", "latitude": lat, "longitude": lon, "altitude_ft": 1000})
    lat, lon = place(1000, 0)
    planes.append({"hex": "400000", "latitude": lat, "longitude": lon})  # the same aircraft twice
    built = build_reading(planes, HOME, 1765467000000, 40.4, previous_tracked="400013")
    assert len(built.reading.aircraft) == contract.MAX_AIRCRAFT
    assert built.tracked == "400000" and built.reading.tracked == 0 and built.reading.radius_km == 40
    assert len({a.hex for a in built.reading.aircraft}) == contract.MAX_AIRCRAFT


# ======================= the coordinator and the sensor =======================

@pytest.mark.skipif(not VECTORS.exists(), reason="outside the zilloscope-sdk repository")
async def test_coordinator_writes_the_shared_vector(hass) -> None:
    """From adsb.lol's answer to the text of the first shared vector (tests/flights/vectors.txt), byte for byte."""
    coordinator, _ = make_coordinator(hass)
    await refresh(coordinator, source_response())
    assert coordinator.last_update_success
    assert coordinator.contract_text() == first_vector_text()


async def test_contract_while_the_source_fails(hass) -> None:
    """The last aircraft stay, in state error, at their measurement's time; then limited; then off."""
    coordinator, _ = make_coordinator(hass)
    await refresh(coordinator, source_response())
    await refresh(coordinator, error=UpdateFailed("HTTP 503"))
    reading = contract.parse(coordinator.contract_text())
    assert (reading.state, reading.time_ms, len(reading.aircraft)) == ("error", 1765467000000, 3)
    coordinator.limited_until_ms = 99999999999999
    reading = contract.parse(coordinator.contract_text())
    assert (reading.state, reading.resume_ms) == ("limit", 99999999999999)
    coordinator.reading_enabled = False
    reading = contract.parse(coordinator.contract_text())
    assert (reading.state, reading.aircraft) == ("off", [])


async def test_contract_before_any_reading(hass) -> None:
    coordinator, _ = make_coordinator(hass)
    reading = contract.parse(coordinator.contract_text())
    assert (reading.state, reading.radius_km, reading.aircraft) == ("ok", 50, [])


async def test_tracked_kept_across_readings(hass) -> None:
    """The coordinator passes the tracked aircraft back: a slightly closer newcomer does not take it."""
    coordinator, _ = make_coordinator(hass)
    first = source_response()
    await refresh(coordinator, first)
    assert coordinator._tracked_hex == "dd1f07"
    second = source_response()
    lat, lon = place(1600, -700)  # 1.75 km: closer than the glider's 2.01 km, not clearly
    second["ac"].append({"hex": "3c6dd4", "flight": "EZY43MP", "lat": lat, "lon": lon, "alt_baro": 3000})
    await refresh(coordinator, second)
    assert coordinator._tracked_hex == "dd1f07"


async def test_display_feed_sensor(hass) -> None:
    coordinator, entry = make_coordinator(hass, facing="n")
    await refresh(coordinator, source_response())
    sensor = DisplayFeedSensor(coordinator, entry)
    assert "contract" in sensor._unrecorded_attributes
    assert sensor.native_value == 3
    text = sensor.extra_state_attributes["contract"]
    assert text.startswith("v1;1765467000000;50;ok;;")
    assert contract.parse(text).aircraft[contract.parse(text).tracked].hex == "39856f"  # facing north: the airliner
    await refresh(coordinator, error=UpdateFailed("HTTP 503"))
    assert sensor.available and contract.parse(sensor.extra_state_attributes["contract"]).state == "error"


async def test_display_feed_is_registered(hass) -> None:
    """The entity is created with the others, and its contract is out of the recorder."""
    hass.config.latitude, hass.config.longitude = HOME
    entry = MockConfigEntry(domain="zilloscope_flights",
                            data={"source_type": "adsb_lol", "radius": 50, "update_interval": 10,
                                  "enable_routes": False, "min_altitude": 0})
    entry.add_to_hass(hass)
    with (
        patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock),
        patch.object(ADSBDataUpdateCoordinator, "_async_fetch_data", AsyncMock(return_value=source_response())),
    ):
        assert await hass.config_entries.async_setup(entry.entry_id)
        await hass.async_block_till_done()
    state = next(s for s in hass.states.async_all("sensor") if s.entity_id.endswith("display_feed"))
    assert state.state == "3"
    assert state.attributes["contract"].startswith("v1;1765467000000;50;ok;;")
