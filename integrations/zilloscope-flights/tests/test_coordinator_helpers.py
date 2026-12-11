"""Tests for Zilloscope Flights coordinator helper functions."""
from __future__ import annotations

from unittest.mock import AsyncMock, MagicMock, patch

import pytest
from homeassistant.config_entries import ConfigEntry
from homeassistant.helpers.update_coordinator import UpdateFailed

from custom_components.zilloscope_flights.coordinator import (
    ADSBDataUpdateCoordinator,
    haversine_distance,
)
from custom_components.zilloscope_flights.const import (
    SOURCE_TYPE_LOCAL,
    SOURCE_TYPE_ADSBEXCHANGE,
)


def test_haversine_distance_known_value() -> None:
    """Haversine distance between two nearby points is approximately correct."""
    # London to a point ~111 km north
    dist = haversine_distance(51.5, -0.1, 52.5, -0.1)
    assert dist == pytest.approx(111.2, rel=0.02)


def test_haversine_distance_same_point() -> None:
    """Distance from a point to itself is zero."""
    assert haversine_distance(10.0, 20.0, 10.0, 20.0) == 0.0


@patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock)
async def test_format_distance_metric(mock_load_db, hass) -> None:
    """Distance formatting respects metric unit system."""
    from homeassistant.util.unit_system import METRIC_SYSTEM
    from pytest_homeassistant.common import MockConfigEntry

    entry = MockConfigEntry(
        domain="zilloscope_flights",
        data={"source_type": "adsb_lol", "radius": 50, "update_interval": 10, "enable_routes": False, "min_altitude": 0},
    )
    entry.add_to_hass(hass)
    hass.config.units = METRIC_SYSTEM
    coordinator = ADSBDataUpdateCoordinator(hass, entry)

    assert coordinator.format_distance(10.0) == "10.0 km"


@patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock)
async def test_format_distance_imperial(mock_load_db, hass) -> None:
    """Distance formatting respects imperial unit system."""
    from homeassistant.util.unit_system import IMPERIAL_SYSTEM
    from pytest_homeassistant.common import MockConfigEntry

    entry = MockConfigEntry(
        domain="zilloscope_flights",
        data={"source_type": "adsb_lol", "radius": 50, "update_interval": 10, "enable_routes": False, "min_altitude": 0},
    )
    entry.add_to_hass(hass)
    hass.config.units = IMPERIAL_SYSTEM
    coordinator = ADSBDataUpdateCoordinator(hass, entry)

    assert coordinator.format_distance(16.09) == "10.0 mi"


@patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock)
async def test_lookup_routes_skipped_when_disabled(mock_load_db, hass) -> None:
    """Route lookup returns empty when disabled."""
    from pytest_homeassistant.common import MockConfigEntry

    entry = MockConfigEntry(
        domain="zilloscope_flights",
        data={"source_type": "adsb_lol", "radius": 50, "update_interval": 10, "enable_routes": False, "min_altitude": 0},
    )
    entry.add_to_hass(hass)
    coordinator = ADSBDataUpdateCoordinator(hass, entry)

    routes = await coordinator._lookup_routes([{"hex": "abc", "flight": "BA123", "lat": 51.0, "lon": -0.1}])
    assert routes == {}


@patch.object(ADSBDataUpdateCoordinator, "_async_load_databases", new_callable=AsyncMock)
async def test_lookup_routes_uses_cache(mock_load_db, hass) -> None:
    """Route lookup returns cached routes without calling the API."""
    from pytest_homeassistant.common import MockConfigEntry

    entry = MockConfigEntry(
        domain="zilloscope_flights",
        data={"source_type": "adsb_lol", "radius": 50, "update_interval": 10, "enable_routes": True, "min_altitude": 0},
    )
    entry.add_to_hass(hass)
    coordinator = ADSBDataUpdateCoordinator(hass, entry)
    coordinator._route_cache["BA123"] = {
        "route": {"origin_icao": "EGLL", "destination_icao": "KLAX"},
        "expires": 9999999999.0,
    }

    routes = await coordinator._lookup_routes([{"hex": "abc", "flight": "BA123", "lat": 51.0, "lon": -0.1}])
    assert routes["BA123"]["origin_icao"] == "EGLL"
