"""Tests for Zilloscope Flights setup, unload and reload, through Home Assistant's own config entry handling."""
from __future__ import annotations

from collections.abc import Generator
from unittest.mock import AsyncMock, patch

import pytest
from homeassistant.config_entries import ConfigEntryState
from homeassistant.core import HomeAssistant
from homeassistant.helpers import entity_registry as er
from pytest_homeassistant.common import MockConfigEntry

from custom_components.zilloscope_flights.const import DOMAIN
from custom_components.zilloscope_flights.coordinator import ADSBDataUpdateCoordinator

ENTRY_DATA = {"source_type": "adsb_lol", "radius": 50, "update_interval": 10, "enable_routes": False, "min_altitude": 0}


def reading(*hexes: str) -> dict:
    """The coordinator's data with these aircraft in the perimeter."""
    return {
        "aircraft": [{"hex": hex_code, "latitude": 51.47, "longitude": -0.46} for hex_code in hexes],
        "aircraft_count": len(hexes),
        "total_messages": 100,
        "radius_km": 50.0,
        "home_latitude": 51.47,
        "home_longitude": -0.46,
        "last_update": 1_700_000_000.0,
    }


@pytest.fixture(autouse=True)
def no_network() -> Generator[AsyncMock]:
    """No database download; each update returns the reading the test sets on the mock."""
    with (
        patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock),
        patch.object(
            ADSBDataUpdateCoordinator, "_async_update_data", new_callable=AsyncMock, return_value=reading("ABC123")
        ) as update,
    ):
        yield update


async def set_up(hass: HomeAssistant) -> MockConfigEntry:
    entry = MockConfigEntry(domain=DOMAIN, data=ENTRY_DATA)
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    return entry


def trackers(hass: HomeAssistant, entry: MockConfigEntry) -> list[str]:
    registry = er.async_get(hass)
    return sorted(
        entity.unique_id.removeprefix(f"{entry.entry_id}_tracker_")
        for entity in er.async_entries_for_config_entry(registry, entry.entry_id)
        if entity.domain == "device_tracker"
    )


async def test_setup_and_unload(hass: HomeAssistant) -> None:
    """The entry loads with its coordinator in its runtime data and its entities, then unloads."""
    entry = await set_up(hass)

    assert entry.state is ConfigEntryState.LOADED
    assert isinstance(entry.runtime_data, ADSBDataUpdateCoordinator)
    registry = er.async_get(hass)
    domains = sorted(entity.domain for entity in er.async_entries_for_config_entry(registry, entry.entry_id))
    assert domains == ["binary_sensor", "binary_sensor", "device_tracker", "sensor", "sensor", "sensor", "sensor", "switch"]

    assert await hass.config_entries.async_unload(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is ConfigEntryState.NOT_LOADED


async def test_reload_makes_a_new_coordinator(hass: HomeAssistant) -> None:
    """Reloading the entry replaces its coordinator."""
    entry = await set_up(hass)
    old_coordinator = entry.runtime_data

    assert await hass.config_entries.async_reload(entry.entry_id)
    await hass.async_block_till_done()

    assert entry.state is ConfigEntryState.LOADED
    assert entry.runtime_data is not old_coordinator


async def test_options_reload_the_entry(hass: HomeAssistant) -> None:
    """Saved options reload the entry, so that its coordinator reads them."""
    entry = await set_up(hass)
    old_coordinator = entry.runtime_data

    result = await hass.config_entries.options.async_init(entry.entry_id)
    result = await hass.config_entries.options.async_configure(result["flow_id"], {"source_type": "adsb_lol"})
    result = await hass.config_entries.options.async_configure(
        result["flow_id"], {"radius": 20, "update_interval": 30, "enable_routes": False, "min_altitude": 0}
    )
    await hass.async_block_till_done()

    assert result["type"] == "create_entry"
    assert entry.runtime_data is not old_coordinator
    assert entry.runtime_data.radius == 20


async def test_trackers_leave_with_their_aircraft(hass: HomeAssistant, no_network: AsyncMock) -> None:
    """A tracker exists while its aircraft is in the perimeter, and is removed from the registry when it leaves."""
    entry = await set_up(hass)
    assert trackers(hass, entry) == ["ABC123"]

    no_network.return_value = reading("ABC123", "DEF456")
    await entry.runtime_data.async_refresh()
    await hass.async_block_till_done()
    assert trackers(hass, entry) == ["ABC123", "DEF456"]

    no_network.return_value = reading("DEF456")
    await entry.runtime_data.async_refresh()
    await hass.async_block_till_done()
    assert trackers(hass, entry) == ["DEF456"]
    assert hass.states.get("device_tracker.zilloscope_flights_abc123") is None

    # Back in the perimeter: a tracker again.
    no_network.return_value = reading("ABC123", "DEF456")
    await entry.runtime_data.async_refresh()
    await hass.async_block_till_done()
    assert trackers(hass, entry) == ["ABC123", "DEF456"]


async def test_trackers_left_from_before_a_restart_go_at_setup(hass: HomeAssistant) -> None:
    """A tracker in the registry whose aircraft is gone (Home Assistant stopped meanwhile) is removed at setup."""
    entry = MockConfigEntry(domain=DOMAIN, data=ENTRY_DATA)
    entry.add_to_hass(hass)
    er.async_get(hass).async_get_or_create(
        "device_tracker", DOMAIN, f"{entry.entry_id}_tracker_OLD999", config_entry=entry
    )

    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()

    assert trackers(hass, entry) == ["ABC123"]
