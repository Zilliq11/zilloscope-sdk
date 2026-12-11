"""Zilloscope Flights switch: whether the integration reads the sources at all."""
from __future__ import annotations

from typing import Any

from homeassistant.components.switch import SwitchEntity
from homeassistant.const import STATE_OFF
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddConfigEntryEntitiesCallback
from homeassistant.helpers.restore_state import RestoreEntity

from .const import SWITCH_READING
from .coordinator import ADSBDataUpdateCoordinator, ZilloscopeFlightsConfigEntry, device_info


async def async_setup_entry(
    hass: HomeAssistant,
    config_entry: ZilloscopeFlightsConfigEntry,
    async_add_entities: AddConfigEntryEntitiesCallback,
) -> None:
    """Set up the reading switch."""
    async_add_entities([ReadingSwitch(config_entry.runtime_data, config_entry)])


class ReadingSwitch(SwitchEntity, RestoreEntity):
    """On by default: the sources are read. Off: no request at all, no aircraft, the flights contract says off (for
    an automation, for instance while no display shows the flights). Kept across restarts."""

    _attr_has_entity_name = True
    _attr_name = "Reading"
    _attr_icon = "mdi:radar"

    def __init__(self, coordinator: ADSBDataUpdateCoordinator, config_entry: ZilloscopeFlightsConfigEntry) -> None:
        self.coordinator = coordinator
        self._attr_unique_id = f"{config_entry.entry_id}_{SWITCH_READING}"
        self._attr_device_info = device_info(coordinator, config_entry)

    async def async_added_to_hass(self) -> None:
        await super().async_added_to_hass()
        last = await self.async_get_last_state()
        if last is not None and last.state == STATE_OFF and self.coordinator.reading_enabled:
            await self._set(False)

    @property
    def is_on(self) -> bool:
        return self.coordinator.reading_enabled

    async def async_turn_on(self, **kwargs: Any) -> None:
        await self._set(True)

    async def async_turn_off(self, **kwargs: Any) -> None:
        await self._set(False)

    async def _set(self, on: bool) -> None:
        self.coordinator.reading_enabled = on
        self.async_write_ha_state()
        # At once, not debounced: the contract says off (or reads again) without waiting.
        await self.coordinator.async_refresh()
