"""Zilloscope Flights integration for Home Assistant."""
from __future__ import annotations

import logging

from homeassistant.const import Platform
from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers import entity_registry as er

from .coordinator import ADSBDataUpdateCoordinator, ZilloscopeFlightsConfigEntry

_LOGGER = logging.getLogger(__name__)

PLATFORMS: list[Platform] = [Platform.SENSOR, Platform.BINARY_SENSOR, Platform.DEVICE_TRACKER, Platform.SWITCH]


async def async_setup_entry(hass: HomeAssistant, entry: ZilloscopeFlightsConfigEntry) -> bool:
    """Set up Zilloscope Flights from a config entry: its coordinator, kept in the entry's runtime data."""
    coordinator = ADSBDataUpdateCoordinator(hass, entry)
    await coordinator.async_config_entry_first_refresh()
    entry.runtime_data = coordinator
    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)

    @callback
    def _async_remove_stale_trackers() -> None:
        """Remove the device trackers of the aircraft no longer in the perimeter, from the registry."""
        if not coordinator.data:
            return

        current_hexes = {
            p.get("hex", "").strip().upper()
            for p in coordinator.data.get("aircraft", [])
        }

        registry = er.async_get(hass)
        prefix = f"{entry.entry_id}_tracker_"
        removed = 0
        for entity in er.async_entries_for_config_entry(registry, entry.entry_id):
            if entity.domain != "device_tracker" or not entity.unique_id.startswith(prefix):
                continue
            hex_code = entity.unique_id[len(prefix):].upper()
            if hex_code not in current_hexes:
                registry.async_remove(entity.entity_id)
                coordinator._tracker_hexes.discard(hex_code)
                removed += 1

        if removed:
            _LOGGER.debug("Removed %d stale aircraft tracker(s)", removed)

    # The trackers left from before a restart go at once, the others after each update.
    _async_remove_stale_trackers()
    entry.async_on_unload(coordinator.async_add_listener(_async_remove_stale_trackers))

    return True


async def async_unload_entry(hass: HomeAssistant, entry: ZilloscopeFlightsConfigEntry) -> bool:
    """Unload a config entry."""
    return await hass.config_entries.async_unload_platforms(entry, PLATFORMS)
