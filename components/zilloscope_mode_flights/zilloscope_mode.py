from esphome.components.zilloscope import registry
from esphome.components.zilloscope_mode import add_mode, mode_schema, platform_name

from . import flights_config

DEPENDENCIES = ["zilloscope"]


def _params(config):
    flights_config.check(config)
    return flights_config.params(config)


registry.register_mode_platform(platform_name(__name__), "flights", "zilloscope::zilloscope_mode_flights_register",
                                _params)

CONFIG_SCHEMA = mode_schema("flights", flights_config.MODE_OPTIONS)


async def to_code(config):
    await add_mode(config)
