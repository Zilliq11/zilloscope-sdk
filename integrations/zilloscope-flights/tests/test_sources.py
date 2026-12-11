"""Tests for the sources, several at once (sources.py and the coordinator's reading): where they are asked, which one
at each update, what happens when one fails, refuses or answers badly, the merging, the reading switch."""
from __future__ import annotations

import math
from unittest.mock import AsyncMock, patch

import pytest
from homeassistant.helpers.update_coordinator import UpdateFailed
from pytest_homeassistant.common import MockConfigEntry

from custom_components.zilloscope_flights import contract
from custom_components.zilloscope_flights.coordinator import ADSBDataUpdateCoordinator, SourceRefused
from custom_components.zilloscope_flights.sources import (
    FAILURE_BACKOFF_MAX_S,
    Malformed,
    Scheduler,
    answer_planes,
    merge,
    online_url,
    request_point,
    retry_after_s,
)

# A public place, not anybody's home.
HOME = (48.85341, 2.34880)
T0 = 1_765_467_000.0


# ======================= pure functions =======================

def test_request_point_is_rounded_and_widened() -> None:
    """The position rounded to 0.01°; the radius widened by 1 km for it, in whole nautical miles."""
    assert request_point(HOME, 50) == (48.85, 2.35, 28)
    assert request_point((-0.004, -0.006), 1) == (0.0, -0.01, 2)
    url = online_url("adsb_fi", HOME, 50)
    assert url == "https://opendata.adsb.fi/api/v3/lat/48.85/lon/2.35/dist/28"
    assert "48.853" not in online_url("adsb_lol", HOME, 50)


def test_rounding_misses_nobody() -> None:
    """The farthest point of the perimeter from the rounded position stays within the radius asked."""
    lat, lon, dist = request_point(HOME, 50)
    north_km = abs(lat - HOME[0]) * 111.2
    east_km = abs(lon - HOME[1]) * 111.2 * math.cos(math.radians(HOME[0]))
    assert 50 + math.hypot(north_km, east_km) <= dist * 1.852


def test_retry_after() -> None:
    assert retry_after_s("120", T0) == 120
    assert retry_after_s("Thu, 11 Dec 2025 15:32:00 GMT", 1765467000.0) == pytest.approx(120, abs=1)
    assert retry_after_s("Thu, 01 Jan 1970 00:00:00 GMT", T0) == 0
    assert retry_after_s("soon", T0) is None
    assert retry_after_s(None, T0) is None


def test_answer_planes() -> None:
    planes, when = answer_planes({"ac": [{"hex": "abc123"}, "junk"], "now": 1765467000123}, T0)
    assert planes == [{"hex": "abc123"}] and when == pytest.approx(1765467000.123)
    planes, when = answer_planes({"aircraft": [], "now": 1765467001.5}, T0)
    assert (planes, when) == ([], 1765467001.5)
    assert answer_planes({"ac": []}, T0)[1] == T0
    for bad in ({"total": 3}, {"ac": "none"}, ["ac"], None, {"aircraft": {"hex": "abc123"}}):
        with pytest.raises(Malformed):
            answer_planes(bad, T0)


def test_merge_keeps_the_freshest_position() -> None:
    """The same aircraft from a receiver and an online source: the freshest position wins, its age counted from the
    newest answer."""
    receiver = ([{"hex": "ABC123", "lat": 1.0, "seen_pos": 0.5}, {"hex": "def456", "lat": 2.0}], T0)
    online = ([{"hex": "abc123", "lat": 9.0, "seen_pos": 4}, {"hex": "~111111", "lat": 3.0, "seen_pos": 1}], T0 + 2)
    planes, when = merge([receiver, online])
    assert when == T0 + 2
    by_hex = {p["hex"].lower(): p for p in planes}
    assert by_hex["abc123"]["lat"] == 1.0 and by_hex["abc123"]["seen_pos"] == 2.5
    assert by_hex["def456"]["seen_pos"] == 2
    assert by_hex["~111111"]["seen_pos"] == 1
    assert merge([]) == ([], 0.0)


# ======================= the scheduler =======================

def test_scheduler_takes_turns_within_the_limits() -> None:
    """adsb.lol once every 3 minutes without a key, adsb.fi in between."""
    scheduler = Scheduler(["adsb_lol", "adsb_fi"])
    order = []
    for tick in range(0, 400, 10):
        now = tick * 1000
        _, online = scheduler.plan(now)
        order.append(online[0])
        scheduler.succeeded(online[0], now)
    assert order[0] == "adsb_lol" and order[1] == "adsb_fi"
    assert order.count("adsb_lol") == 3  # at 0, 180 and 360 s
    assert [i * 10 for i, s in enumerate(order) if s == "adsb_lol"] == [0, 180, 360]


def test_scheduler_failures_and_refusals() -> None:
    scheduler = Scheduler(["adsb_fi", "adsb_lol"])
    scheduler.failed("adsb_fi", 0)
    assert scheduler.health["adsb_fi"].blocked_until_ms == 30_000
    scheduler.failed("adsb_fi", 30_000)
    assert scheduler.health["adsb_fi"].blocked_until_ms == 90_000
    for _ in range(10):
        scheduler.failed("adsb_fi", 0)
    assert scheduler.health["adsb_fi"].blocked_until_ms == FAILURE_BACKOFF_MAX_S * 1000
    assert scheduler.plan(1000)[1] == ["adsb_lol"]
    assert scheduler.limited_until_ms(1000) is None
    scheduler.refused("adsb_lol", 1000, 3600)
    assert scheduler.limited_until_ms(2000) is None  # adsb.fi fails, it does not refuse
    scheduler.refused("adsb_fi", 2000, None)
    assert scheduler.limited_until_ms(3000) == 602_000
    assert scheduler.summary(3000)["adsb.lol"] == {"state": "limited", "requests": 1, "errors": 1}
    scheduler.succeeded("adsb_fi", 700_000)
    assert scheduler.limited_until_ms(700_000) is None
    assert scheduler.summary(700_000)["adsb.fi"]["state"] == "ok"


def test_scheduler_reads_a_receiver_every_time() -> None:
    scheduler = Scheduler(["local", "adsb_fi"])
    for now in (0, 1000, 2000):
        local, online = scheduler.plan(now)
        assert local == ["local"]
        scheduler.succeeded("local", now)


# ======================= the coordinator =======================

def coordinator_for(hass, **data):
    hass.config.latitude, hass.config.longitude = HOME
    entry = MockConfigEntry(
        domain="zilloscope_flights",
        data={"source_type": "adsb_lol", "radius": 50, "update_interval": 10, "enable_routes": False,
              "min_altitude": 0, **data},
    )
    entry.add_to_hass(hass)
    with patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock):
        return ADSBDataUpdateCoordinator(hass, entry)


def plane(hex_code: str, north_km: float, **fields) -> dict:
    return {"hex": hex_code, "lat": HOME[0] + north_km / 111.195, "lon": HOME[1], "alt_baro": 30000, **fields}


class Sources:
    """The answers of fake sources by host; an exception to raise, or a dict to answer."""

    def __init__(self, **answers) -> None:
        self.answers = answers
        self.calls: list[str] = []

    async def fetch(self, url, headers=None, retries=2, verify_ssl=None):
        self.calls.append(url)
        for host, answer in self.answers.items():
            if host in url:
                if isinstance(answer, Exception):
                    raise answer
                return answer
        raise UpdateFailed(f"no fake source for {url}")


async def update(coordinator, sources: Sources, at: float) -> None:
    with (
        patch.object(ADSBDataUpdateCoordinator, "_async_fetch_data", side_effect=sources.fetch),
        patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock),
        patch("custom_components.zilloscope_flights.coordinator.time.time", return_value=at),
    ):
        await coordinator.async_refresh()


def answer(*planes, now=T0) -> dict:
    return {"ac": list(planes), "now": int(now * 1000)}


async def test_default_sources(hass) -> None:
    assert coordinator_for(hass).sources == ["adsb_lol", "adsb_fi"]
    assert coordinator_for(hass, source_type="adsb_fi").sources == ["adsb_fi", "adsb_lol"]
    assert coordinator_for(hass, source_type="local", host="192.168.1.5").sources == ["local"]
    assert coordinator_for(hass, extra_sources=[]).sources == ["adsb_lol"]
    assert coordinator_for(hass, extra_sources=["adsb_fi", "adsb_lol", "bogus"]).sources == ["adsb_lol", "adsb_fi"]


async def test_requests_use_the_rounded_position(hass) -> None:
    """No request carries the exact position; the answers are filtered against it."""
    coordinator = coordinator_for(hass, latitude=45.9234, longitude=-1.0466)
    sources = Sources(**{"adsb.lol": answer(), "adsb.fi": answer()})
    await update(coordinator, sources, T0)
    await update(coordinator, sources, T0 + 10)
    assert all("45.92" in url and "-1.05" in url for url in sources.calls)
    assert not any("45.9234" in url or "1.0466" in url for url in sources.calls)
    assert coordinator.configuration_url is None


async def test_takes_turns_and_filters(hass) -> None:
    coordinator = coordinator_for(hass, min_altitude=1000)
    sources = Sources(**{
        "adsb.lol": answer(plane("aaaaaa", 10), plane("bbbbbb", 60), plane("cccccc", 5, alt_baro="ground")),
        "adsb.fi": answer(plane("dddddd", 20)),
    })
    await update(coordinator, sources, T0)
    assert [a["hex"] for a in coordinator.data["aircraft"]] == ["aaaaaa"]  # 60 km out, on the ground below 1000 ft
    await update(coordinator, sources, T0 + 10)
    assert [a["hex"] for a in coordinator.data["aircraft"]] == ["dddddd"]
    assert ["adsb.lol" in url for url in sources.calls] == [True, False]


async def test_falls_back_when_a_source_fails(hass) -> None:
    """adsb.lol down: adsb.fi in the same update; adsb.lol set aside, asked again after 30 s."""
    coordinator = coordinator_for(hass)
    sources = Sources(**{"adsb.lol": UpdateFailed("HTTP 503"), "adsb.fi": answer(plane("dddddd", 20))})
    await update(coordinator, sources, T0)
    assert coordinator.last_update_success
    assert [a["hex"] for a in coordinator.data["aircraft"]] == ["dddddd"]
    with patch("custom_components.zilloscope_flights.coordinator.time.time", return_value=T0 + 1):
        assert coordinator.sources_summary()["adsb.lol"]["state"] == "failing"
    assert len(sources.calls) == 2


@pytest.mark.parametrize("bad", [
    {"error": "Missing or invalid API key"},  # an error page in JSON
    {"aircraft_list": []},  # a changed format
    ValueError("Expecting value: line 1 column 1"),  # HTML, not JSON
])
async def test_falls_back_on_a_bad_answer(hass, bad) -> None:
    coordinator = coordinator_for(hass)
    sources = Sources(**{"adsb.lol": bad, "adsb.fi": answer(plane("dddddd", 20))})
    await update(coordinator, sources, T0)
    assert coordinator.last_update_success
    assert coordinator.sources_summary()["adsb.lol"]["errors"] == 1


async def test_every_source_failing_is_an_error(hass) -> None:
    coordinator = coordinator_for(hass)
    await update(coordinator, Sources(**{"adsb.lol": answer(plane("aaaaaa", 10))}), T0)
    failing = Sources(**{"adsb.fi": UpdateFailed("timeout")})
    await update(coordinator, failing, T0 + 10)  # adsb.lol waits for its 3 minutes, adsb.fi fails
    assert not coordinator.last_update_success
    reading = contract.parse(coordinator.contract_text())
    assert reading.state == "error" and [a.hex for a in reading.aircraft] == ["aaaaaa"]
    await update(coordinator, failing, T0 + 20)  # adsb.fi set aside, adsb.lol waiting: still an error
    assert not coordinator.last_update_success


async def test_every_source_refusing_is_limited(hass) -> None:
    """429 from both: the contract says limit, until the first accepts again; then reading resumes."""
    coordinator = coordinator_for(hass)
    sources = Sources(**{"adsb.lol": SourceRefused(3600), "adsb.fi": SourceRefused(None)})
    await update(coordinator, sources, T0)
    reading = contract.parse(coordinator.contract_text())
    assert reading.state in ("limit", "error")  # the contract's limit is judged against the clock
    assert coordinator.limited_until_ms == int((T0 + 600) * 1000)
    with patch("custom_components.zilloscope_flights.coordinator.time.time", return_value=T0 + 1):
        reading = contract.parse(coordinator.contract_text())
    assert (reading.state, reading.resume_ms) == ("limit", int((T0 + 600) * 1000))
    sources.answers["adsb.fi"] = answer(plane("dddddd", 20), now=T0 + 600)
    await update(coordinator, sources, T0 + 600)
    assert coordinator.last_update_success and coordinator.limited_until_ms is None


async def test_one_source_waiting_reads_nothing_new(hass) -> None:
    """adsb.lol alone: one request every 3 minutes; in between the last aircraft stay, without a request."""
    coordinator = coordinator_for(hass, extra_sources=[])
    sources = Sources(**{"adsb.lol": answer(plane("aaaaaa", 10))})
    await update(coordinator, sources, T0)
    await update(coordinator, sources, T0 + 10)
    assert len(sources.calls) == 1 and coordinator.last_update_success
    assert contract.parse(coordinator.contract_text()).time_ms == int(T0 * 1000)
    await update(coordinator, sources, T0 + 180)
    assert len(sources.calls) == 2


async def test_receiver_and_online_merged(hass) -> None:
    """A local receiver every time, merged with the online source's turn: the freshest position of each."""
    coordinator = coordinator_for(hass, source_type="local", host="192.168.1.5", extra_sources=["adsb_fi"])
    sources = Sources(**{
        "192.168.1.5": {"aircraft": [plane("aaaaaa", 10, seen_pos=0.2), plane("eeeeee", 3, seen_pos=1)],
                        "now": T0},
        "adsb.fi": answer(plane("aaaaaa", 30, seen_pos=5), plane("dddddd", 20)),
    })
    await update(coordinator, sources, T0)
    by_hex = {a["hex"]: a for a in coordinator.data["aircraft"]}
    assert sorted(by_hex) == ["aaaaaa", "dddddd", "eeeeee"]
    assert by_hex["aaaaaa"]["distance_km"] == pytest.approx(10, abs=0.1)
    assert len(sources.calls) == 2


async def test_reading_off(hass) -> None:
    coordinator = coordinator_for(hass)
    coordinator.reading_enabled = False
    sources = Sources(**{"adsb.lol": answer(plane("aaaaaa", 10))})
    await update(coordinator, sources, T0)
    assert sources.calls == [] and coordinator.data["aircraft"] == []
    assert contract.parse(coordinator.contract_text()).state == "off"


async def test_429_is_told_by_the_fetch(hass, aioclient_mock) -> None:
    coordinator = coordinator_for(hass)
    aioclient_mock.get("https://example.com/data", status=429, headers={"Retry-After": "90"})
    with pytest.raises(SourceRefused) as refused:
        await coordinator._async_fetch_data("https://example.com/data", retries=0)
    assert refused.value.retry_after_s == 90


# ======================= entities =======================

async def setup_entry(hass, **data) -> MockConfigEntry:
    hass.config.latitude, hass.config.longitude = HOME
    entry = MockConfigEntry(domain="zilloscope_flights", data={
        "source_type": "adsb_lol", "radius": 50, "update_interval": 10, "enable_routes": False, "min_altitude": 0,
        **data})
    entry.add_to_hass(hass)
    with (
        patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock),
        patch.object(ADSBDataUpdateCoordinator, "_async_fetch_data",
                     AsyncMock(return_value=answer(plane("aaaaaa", 10)))),
    ):
        assert await hass.config_entries.async_setup(entry.entry_id)
        await hass.async_block_till_done()
    return entry


async def test_entities_named_under_the_device(hass) -> None:
    """Stable identifiers for the displays' YAML, and no position in the device nor the attributes."""
    from homeassistant.helpers import device_registry as dr

    entry = await setup_entry(hass)
    for entity_id in ("sensor.zilloscope_flights_display_feed", "sensor.zilloscope_flights_aircraft_in_range",
                      "switch.zilloscope_flights_reading", "binary_sensor.zilloscope_flights_aircraft_nearby"):
        assert hass.states.get(entity_id) is not None, entity_id
    device = next(iter(dr.async_entries_for_config_entry(dr.async_get(hass), entry.entry_id)))
    assert device.name == "Zilloscope Flights" and device.configuration_url is None
    attributes = hass.states.get("sensor.zilloscope_flights_aircraft_in_range").attributes
    assert "home_latitude" not in attributes and "source_url" not in attributes
    assert set(attributes["sources"]) == {"adsb.lol", "adsb.fi"}
    for state in hass.states.async_all():
        if "zilloscope_flights" in state.entity_id:
            assert str(HOME[0]) not in str(state.attributes), state.entity_id


async def test_reading_switch(hass) -> None:
    entry = await setup_entry(hass)
    coordinator = entry.runtime_data
    assert hass.states.get("switch.zilloscope_flights_reading").state == "on"
    with patch.object(ADSBDataUpdateCoordinator, "_async_fetch_data", AsyncMock()) as fetch:
        await hass.services.async_call("switch", "turn_off", {"entity_id": "switch.zilloscope_flights_reading"},
                                       blocking=True)
        await hass.async_block_till_done()
        assert fetch.call_count == 0
    assert hass.states.get("switch.zilloscope_flights_reading").state == "off"
    assert not coordinator.reading_enabled
    assert hass.states.get("sensor.zilloscope_flights_display_feed").state == "0"
    assert ";off;" in hass.states.get("sensor.zilloscope_flights_display_feed").attributes["contract"]
    with patch.object(ADSBDataUpdateCoordinator, "_async_fetch_data",
                      AsyncMock(return_value=answer(plane("aaaaaa", 10)))):
        await hass.services.async_call("switch", "turn_on", {"entity_id": "switch.zilloscope_flights_reading"},
                                       blocking=True)
        await hass.async_block_till_done()
    assert coordinator.reading_enabled


async def test_reading_switch_restored_off(hass) -> None:
    from homeassistant.core import State
    from pytest_homeassistant.common import mock_restore_cache

    mock_restore_cache(hass, [State("switch.zilloscope_flights_reading", "off")])
    entry = await setup_entry(hass)
    assert not entry.runtime_data.reading_enabled
    assert hass.states.get("switch.zilloscope_flights_reading").state == "off"
