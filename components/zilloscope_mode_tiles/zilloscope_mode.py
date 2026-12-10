import esphome.config_validation as cv

from esphome.components.zilloscope import registry
from esphome.components.zilloscope_mode import add_mode, mode_schema, platform_name

from . import tiles_config

DEPENDENCIES = ["zilloscope"]


def _view(config):
    """The traits the mode's view declares (tiles_config.py), and its name."""
    info = registry.get(config["view"]["kind"], config["view"]["type"])
    return (info.traits if info else {}), config["view"]["type"]


def _params(config):
    traits, view = _view(config)
    tiles_config.check(config, traits, view)
    return tiles_config.params(config, traits)


def _icons(config):
    return tiles_config.used_icons(config, _view(config)[0])


registry.register_mode_platform(
    platform_name(__name__), "tiles", "zilloscope::zilloscope_mode_tiles_register", _params, icons=_icons
)

CONFIG_SCHEMA = mode_schema("tiles", tiles_config.MODE_OPTIONS)


async def to_code(config):
    await add_mode(config)
