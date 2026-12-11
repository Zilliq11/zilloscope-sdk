from esphome.components.zilloscope import registry
from esphome.components.zilloscope_mode import add_mode, mode_schema, platform_name

from . import media_config

DEPENDENCIES = ["zilloscope"]


def _params(config):
    media_config.check(config)
    return media_config.params(config)


registry.register_mode_platform(platform_name(__name__), "media", "zilloscope::zilloscope_mode_media_register", _params)

CONFIG_SCHEMA = mode_schema("media", media_config.MODE_OPTIONS)


async def to_code(config):
    await add_mode(config)
